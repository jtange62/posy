//! Audio output: runs the engine on the default output device.

use crate::engine::{Engine, Msg};
use crate::performer::Display;
use cpal::traits::{DeviceTrait, HostTrait, StreamTrait};
use cpal::{FromSample, SampleFormat, SizedSample};
use std::sync::mpsc::Receiver;
use std::sync::{Arc, Mutex};

/// Keeps the audio stream alive; dropping it stops the sound.
pub struct AudioOutput {
    _stream: cpal::Stream,
    pub device_name: String,
    pub sample_rate: u32,
}

/// Starts playing. Messages arrive on `messages`; what the screen should show goes to `display`.
pub fn start(messages: Receiver<Msg>, display: Arc<Mutex<Display>>) -> Result<AudioOutput, String> {
    let host = cpal::default_host();
    let device = host.default_output_device().ok_or("No audio output device found")?;
    let device_name = device.name().unwrap_or_else(|_| "Unknown device".into());
    let supported = device.default_output_config().map_err(|e| format!("Could not read the output format: {e}"))?;
    let sample_rate = supported.sample_rate().0;
    let format = supported.sample_format();
    let config: cpal::StreamConfig = supported.into();

    let stream = match format {
        SampleFormat::F32 => build::<f32>(&device, &config, messages, display),
        SampleFormat::I16 => build::<i16>(&device, &config, messages, display),
        SampleFormat::U16 => build::<u16>(&device, &config, messages, display),
        SampleFormat::I32 => build::<i32>(&device, &config, messages, display),
        other => Err(format!("Unsupported sample format: {other}")),
    }?;

    stream.play().map_err(|e| format!("Could not start audio: {e}"))?;
    Ok(AudioOutput { _stream: stream, device_name, sample_rate })
}

fn build<T>(
    device: &cpal::Device,
    config: &cpal::StreamConfig,
    messages: Receiver<Msg>,
    display: Arc<Mutex<Display>>,
) -> Result<cpal::Stream, String>
where
    T: SizedSample + FromSample<f32>,
{
    let channels = config.channels.max(1) as usize;
    let mut engine = Engine::new(config.sample_rate.0 as f32);
    let mut left: Vec<f32> = Vec::with_capacity(8192);
    let mut right: Vec<f32> = Vec::with_capacity(8192);

    device
        .build_output_stream(
            config,
            move |output: &mut [T], _: &cpal::OutputCallbackInfo| {
                while let Ok(msg) = messages.try_recv() {
                    engine.handle(msg);
                }

                let frames = output.len() / channels;
                left.resize(frames, 0.0);
                right.resize(frames, 0.0);
                engine.process(&mut left, &mut right);

                for (frame, (l, r)) in output.chunks_mut(channels).zip(left.iter().zip(right.iter())) {
                    if channels == 1 {
                        frame[0] = T::from_sample((l + r) * 0.5);
                    } else {
                        frame[0] = T::from_sample(*l);
                        frame[1] = T::from_sample(*r);
                        for extra in &mut frame[2..] {
                            *extra = T::from_sample(0.0);
                        }
                    }
                }

                // Never wait for the interface: skip the update if it is reading right now.
                if let Ok(mut shown) = display.try_lock() {
                    *shown = engine.display();
                }
            },
            |error| eprintln!("Audio stream error: {error}"),
            None,
        )
        .map_err(|e| format!("Could not open the audio output: {e}"))
}
