//! MIDI input: listens to every connected MIDI device.

use crate::engine::Msg;
use crate::midimap::{MapEvent, Routed, Router};
use crate::performer::KeyEvent;
use midir::{Ignore, MidiInput, MidiInputConnection};
use std::sync::mpsc::Sender;
use std::sync::{Arc, Mutex};

/// Open connections; dropping this closes them.
#[derive(Default)]
pub struct MidiInputs {
    _connections: Vec<MidiInputConnection<()>>,
    pub names: Vec<String>,
    pub error: Option<String>,
}

/// Turns raw MIDI bytes into a message for the engine.
pub fn parse(bytes: &[u8]) -> Option<Msg> {
    let (&status, data) = bytes.split_first()?;
    let d1 = data.first().copied().unwrap_or(0) & 0x7f;
    let d2 = data.get(1).copied().unwrap_or(0) & 0x7f;

    match status & 0xf0 {
        0x90 if d2 > 0 => Some(Msg::Key(KeyEvent::Down { note: d1, velocity: d2 })),
        0x80 | 0x90 => Some(Msg::Key(KeyEvent::Up { note: d1 })),
        0xb0 => match d1 {
            64 => Some(Msg::SustainPedal(d2 >= 64)),
            120 | 123 => Some(Msg::Key(KeyEvent::AllOff)),
            _ => None,
        },
        0xe0 => {
            let value = ((d2 as i32) << 7 | d1 as i32) - 8192;
            Some(Msg::Bend(2.0 * value as f32 / 8192.0))
        }
        _ => None,
    }
}

/// Where mapped pads and knobs go instead of to the engine: the window, which is woken to act on them.
#[derive(Clone)]
pub struct Mapped {
    pub router: Arc<Mutex<Router>>,
    pub events: Sender<MapEvent>,
    pub wake: Arc<dyn Fn() + Send + Sync>,
}

/// Connects to every MIDI input port that is present right now.
pub fn connect_all(messages: &Sender<Msg>, mapped: &Mapped) -> MidiInputs {
    let mut inputs = MidiInputs::default();

    let probe = match MidiInput::new("Posy") {
        Ok(probe) => probe,
        Err(e) => {
            inputs.error = Some(format!("MIDI is unavailable: {e}"));
            return inputs;
        }
    };

    for port in probe.ports() {
        let name = probe.port_name(&port).unwrap_or_else(|_| "MIDI input".into());

        // Each connection uses up one client.
        let Ok(mut client) = MidiInput::new("Posy") else { continue };
        client.ignore(Ignore::All);
        let tx = messages.clone();
        let mapped = mapped.clone();

        let connection = client.connect(
            &port,
            "posy-in",
            move |_, bytes, _| {
                let routed = match mapped.router.lock() {
                    Ok(mut router) => router.route(bytes),
                    Err(_) => Routed::Pass,
                };
                match routed {
                    Routed::Pass => {
                        if let Some(msg) = parse(bytes) {
                            let _ = tx.send(msg);
                        }
                    }
                    Routed::Swallow => {}
                    Routed::Event(event) => {
                        let _ = mapped.events.send(event);
                        (mapped.wake)();
                    }
                }
            },
            (),
        );

        match connection {
            Ok(connection) => {
                inputs._connections.push(connection);
                inputs.names.push(name);
            }
            Err(e) => inputs.error = Some(format!("Could not open {name}: {e}")),
        }
    }

    inputs
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn parses_notes_pedal_and_bend() {
        assert!(matches!(parse(&[0x90, 60, 100]), Some(Msg::Key(KeyEvent::Down { note: 60, velocity: 100 }))));
        assert!(matches!(parse(&[0x93, 60, 0]), Some(Msg::Key(KeyEvent::Up { note: 60 }))));
        assert!(matches!(parse(&[0x80, 60, 64]), Some(Msg::Key(KeyEvent::Up { note: 60 }))));
        assert!(matches!(parse(&[0xb0, 64, 127]), Some(Msg::SustainPedal(true))));
        assert!(matches!(parse(&[0xb0, 64, 0]), Some(Msg::SustainPedal(false))));
        assert!(matches!(parse(&[0xb0, 123, 0]), Some(Msg::Key(KeyEvent::AllOff))));
        assert!(matches!(parse(&[0xe0, 0, 64]), Some(Msg::Bend(b)) if b == 0.0));
        assert!(matches!(parse(&[0xe0, 127, 127]), Some(Msg::Bend(b)) if b > 1.99));
        assert!(parse(&[0xf8]).is_none());
        assert!(parse(&[]).is_none());
    }
}
