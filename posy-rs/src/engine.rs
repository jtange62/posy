//! The whole instrument: keys in, audio out. Holds every setting in `Params`.

use crate::chord::{ChordSpec, Quality, Scale, Spread, VoicingMode, EXT_6, EXT_9, EXT_MAJ7, EXT_MIN7};
use crate::fx::{Chorus, Delay, Reverb, Smoothed};
use crate::key::{Player, Steps, RHYTHMS};
use crate::performer::{ArpPattern, Display, KeyEvent, NoteEvent, PerformSettings, Performer, PlayMode, Timed};
use crate::synth::{sound_index, Synth, SynthSettings, SOUNDS};
use serde::{Deserialize, Serialize};

#[derive(Clone, Copy, Debug, PartialEq, Eq, Default, Serialize, Deserialize)]
pub enum ArpRate {
    Quarter,
    Eighth,
    EighthTriplet,
    #[default]
    Sixteenth,
    SixteenthTriplet,
    ThirtySecond,
}

impl ArpRate {
    pub const ALL: [ArpRate; 6] = [
        ArpRate::Quarter,
        ArpRate::Eighth,
        ArpRate::EighthTriplet,
        ArpRate::Sixteenth,
        ArpRate::SixteenthTriplet,
        ArpRate::ThirtySecond,
    ];

    pub fn label(self) -> &'static str {
        match self {
            ArpRate::Quarter => "1/4",
            ArpRate::Eighth => "1/8",
            ArpRate::EighthTriplet => "1/8T",
            ArpRate::Sixteenth => "1/16",
            ArpRate::SixteenthTriplet => "1/16T",
            ArpRate::ThirtySecond => "1/32",
        }
    }

    /// Step length in quarter notes.
    pub fn beats(self) -> f64 {
        match self {
            ArpRate::Quarter => 1.0,
            ArpRate::Eighth => 0.5,
            ArpRate::EighthTriplet => 1.0 / 3.0,
            ArpRate::Sixteenth => 0.25,
            ArpRate::SixteenthTriplet => 1.0 / 6.0,
            ArpRate::ThirtySecond => 0.125,
        }
    }
}

/// Sounds are saved by name, so presets keep working if the list is reordered.
mod sound_by_name {
    use super::{sound_index, SOUNDS};
    use serde::{Deserialize, Deserializer, Serializer};

    pub fn serialize<S: Serializer>(index: &usize, serializer: S) -> Result<S::Ok, S::Error> {
        serializer.serialize_str(SOUNDS[(*index).min(SOUNDS.len() - 1)].name)
    }

    pub fn deserialize<'de, D: Deserializer<'de>>(deserializer: D) -> Result<usize, D::Error> {
        let name = String::deserialize(deserializer)?;
        Ok(sound_index(&name).unwrap_or(0))
    }
}

/// Every setting of the instrument. This is also what a preset stores.
#[derive(Clone, Copy, Debug, PartialEq, Serialize, Deserialize)]
#[serde(default)]
pub struct Params {
    #[serde(with = "sound_by_name")]
    pub sound: usize,

    pub quality: Quality,
    pub ext_6: bool,
    pub ext_min7: bool,
    pub ext_maj7: bool,
    pub ext_9: bool,

    /// 0..1
    pub voicing: f32,
    pub voicing_mode: VoicingMode,
    pub spread: Spread,
    pub bass: bool,

    pub key_lock: bool,
    /// 0 = C ... 11 = B
    pub key_root: i32,
    pub scale: Scale,

    pub mode: PlayMode,
    /// 5..150
    pub strum_ms: f32,
    pub arp_pattern: ArpPattern,
    pub arp_rate: ArpRate,
    /// 1..3
    pub arp_octaves: u32,
    pub keyswitches: bool,

    /// -1..1
    pub tone: f32,
    /// -1..1
    pub attack: f32,
    /// -1..1
    pub release: f32,
    /// 0..1
    pub chorus: f32,
    /// 0..1
    pub delay: f32,
    /// 0..1
    pub reverb: f32,
    /// -36..6
    pub volume_db: f32,
}

impl Default for Params {
    fn default() -> Self {
        Self {
            sound: 0,
            quality: Quality::Auto,
            ext_6: false,
            ext_min7: false,
            ext_maj7: false,
            ext_9: false,
            voicing: 0.5,
            voicing_mode: VoicingMode::VoiceLead,
            spread: Spread::Close,
            bass: true,
            key_lock: false,
            key_root: 0,
            scale: Scale::Major,
            mode: PlayMode::Chord,
            strum_ms: 35.0,
            arp_pattern: ArpPattern::Up,
            arp_rate: ArpRate::Sixteenth,
            arp_octaves: 1,
            keyswitches: true,
            tone: 0.0,
            attack: 0.0,
            release: 0.0,
            chorus: 0.25,
            delay: 0.0,
            reverb: 0.3,
            volume_db: -6.0,
        }
    }
}

impl Params {
    /// Pulls every value into its legal range (for presets edited by hand).
    pub fn sanitised(mut self) -> Self {
        self.sound = self.sound.min(SOUNDS.len() - 1);
        self.voicing = self.voicing.clamp(0.0, 1.0);
        self.key_root = self.key_root.rem_euclid(12);
        self.strum_ms = self.strum_ms.clamp(5.0, 150.0);
        self.arp_octaves = self.arp_octaves.clamp(1, 3);
        self.tone = self.tone.clamp(-1.0, 1.0);
        self.attack = self.attack.clamp(-1.0, 1.0);
        self.release = self.release.clamp(-1.0, 1.0);
        self.chorus = self.chorus.clamp(0.0, 1.0);
        self.delay = self.delay.clamp(0.0, 1.0);
        self.reverb = self.reverb.clamp(0.0, 1.0);
        self.volume_db = self.volume_db.clamp(-36.0, 6.0);
        self
    }

    pub fn extensions(&self) -> u32 {
        (if self.ext_6 { EXT_6 } else { 0 })
            | (if self.ext_min7 { EXT_MIN7 } else { 0 })
            | (if self.ext_maj7 { EXT_MAJ7 } else { 0 })
            | (if self.ext_9 { EXT_9 } else { 0 })
    }

    pub fn perform_settings(&self) -> PerformSettings {
        PerformSettings {
            spec: ChordSpec {
                root: 60,
                quality: self.quality,
                extensions: self.extensions(),
                key_lock: self.key_lock,
                key_root: self.key_root,
                scale: self.scale,
                voicing_mode: self.voicing_mode,
                voicing: self.voicing,
                spread: self.spread,
                bass: self.bass,
            },
            mode: self.mode,
            strum_ms: self.strum_ms,
            arp_pattern: self.arp_pattern,
            arp_step_beats: self.arp_rate.beats(),
            arp_octaves: self.arp_octaves,
            keyswitches: self.keyswitches,
        }
    }

    fn synth_settings(&self) -> SynthSettings {
        SynthSettings { sound: self.sound, tone: self.tone, attack_trim: self.attack, release_trim: self.release }
    }
}

/// Messages from the interface and MIDI inputs to the audio thread.
#[derive(Clone, Copy, Debug)]
pub enum Msg {
    Key(KeyEvent),
    Params(Params),
    Tempo(f64),
    /// Pitch bend in semitones.
    Bend(f32),
    SustainPedal(bool),
    /// The progression to play, as the keys it presses; `None` stops it.
    Progression(Option<Steps>),
    /// The rhythm the progression is played in, as a place in the list.
    Rhythm(usize),
    /// Holds one chord of a progression from the window: the key it presses and
    /// what it adds to the chord. `None` lets go. A playing progression stops.
    Audition(Option<(u8, u32)>),
}

pub struct Engine {
    sample_rate: f32,
    params: Params,
    tempo: f64,
    performer: Performer,
    progression: Option<Steps>,
    rhythm: usize,
    player: Player,
    /// The chord the window wants held, and the one that is.
    audition: Option<(u8, u32)>,
    auditioned: Option<(u8, u32)>,
    synth: Synth,
    chorus: Chorus,
    delay: Delay,
    reverb: Reverb,
    gain: Smoothed,
    keys: Vec<Timed<KeyEvent>>,
    notes: Vec<Timed<NoteEvent>>,
}

fn db_to_gain(db: f32) -> f32 {
    10f32.powf(db / 20.0)
}

impl Engine {
    /// The longest stretch rendered in one go; longer requests are split.
    const MAX_BLOCK: usize = 1024;

    pub fn new(sample_rate: f32) -> Self {
        let params = Params::default();
        Self {
            sample_rate,
            params,
            tempo: 120.0,
            performer: Performer::new(),
            progression: None,
            rhythm: 0,
            player: Player::default(),
            audition: None,
            auditioned: None,
            synth: Synth::new(sample_rate),
            chorus: Chorus::new(sample_rate),
            delay: Delay::new(sample_rate),
            reverb: Reverb::new(sample_rate),
            gain: Smoothed::new(db_to_gain(params.volume_db), sample_rate, 0.05),
            keys: Vec::with_capacity(256),
            notes: Vec::with_capacity(1024),
        }
    }

    /// Applies a message. Keys take effect at the start of the next `process` call.
    pub fn handle(&mut self, msg: Msg) {
        match msg {
            Msg::Key(event) => {
                if self.keys.len() < self.keys.capacity() {
                    self.keys.push(Timed { time: 0, event });
                }
            }
            Msg::Params(params) => self.params = params.sanitised(),
            Msg::Tempo(bpm) => self.tempo = bpm.clamp(20.0, 400.0),
            Msg::Bend(semitones) => self.synth.set_pitch_bend(semitones),
            Msg::SustainPedal(down) => self.synth.set_sustain_pedal(down),
            Msg::Progression(steps) => self.progression = steps,
            Msg::Rhythm(index) => self.rhythm = index.min(RHYTHMS.len() - 1),
            Msg::Audition(chord) => {
                if chord.is_some() {
                    self.progression = None;
                }
                self.audition = chord;
            }
        }
    }

    pub fn display(&self) -> Display {
        Display { progression_step: self.player.step(), ..self.performer.display() }
    }

    /// Fills `left` and `right` (same length) with the next stretch of audio.
    pub fn process(&mut self, left: &mut [f32], right: &mut [f32]) {
        let total = left.len().min(right.len());
        let mut start = 0;

        while start < total {
            let end = (start + Self::MAX_BLOCK).min(total);
            self.process_block(&mut left[start..end], &mut right[start..end]);
            start = end;
        }
    }

    fn process_block(&mut self, left: &mut [f32], right: &mut [f32]) {
        let n = left.len();
        left.fill(0.0);
        right.fill(0.0);

        // The progression presses its keys after any that arrived from outside.
        let from_outside = self.keys.len();
        self.player.process(self.progression.as_ref(), &RHYTHMS[self.rhythm], &mut self.keys, n, self.sample_rate as f64, self.tempo);

        // Its keys are the app's own: they are counted apart from the same keys held by hand.
        for key in &mut self.keys[from_outside..] {
            key.event = match key.event {
                KeyEvent::Down { note, velocity } => KeyEvent::OwnDown { note, velocity },
                KeyEvent::Up { note } => KeyEvent::OwnUp { note },
                other => other,
            };
        }

        // A chord held from the window goes down after anything the progression let go of.
        if self.audition != self.auditioned {
            let mut events = [None; 4];
            if let Some((note, _)) = self.auditioned {
                if self.audition.is_none() && self.player.step().is_none() {
                    // Keys played by hand are plain again, one still held included.
                    events[0] = Some(KeyEvent::Colour { extensions: 0 });
                }
                events[1] = Some(KeyEvent::OwnUp { note });
            }
            if let Some((note, extensions)) = self.audition {
                events[2] = Some(KeyEvent::Colour { extensions });
                events[3] = Some(KeyEvent::OwnDown { note, velocity: 96 });
            }
            let mut at = self.keys.iter().position(|key| key.time > 0).unwrap_or(self.keys.len());
            for event in events.into_iter().flatten() {
                if self.keys.len() < self.keys.capacity() {
                    self.keys.insert(at, Timed { time: 0, event });
                    at += 1;
                }
            }
            self.auditioned = self.audition;
        }

        // Keys in, chord notes out.
        self.notes.clear();
        self.performer.process(
            &self.keys,
            &mut self.notes,
            n,
            self.sample_rate as f64,
            self.tempo,
            &self.params.perform_settings(),
        );
        self.keys.clear();

        // Render the synth between note events so they land on the exact sample.
        self.synth.set_settings(self.params.synth_settings());
        let mut position = 0;
        for i in 0..self.notes.len() {
            let Timed { time, event } = self.notes[i];
            let time = time.min(n);
            if time > position {
                self.synth.render(&mut left[position..time], &mut right[position..time]);
                position = time;
            }
            match event {
                NoteEvent::On { note, velocity } => self.synth.note_on(note, velocity),
                NoteEvent::Off { note } => self.synth.note_off(note),
            }
        }
        if position < n {
            self.synth.render(&mut left[position..], &mut right[position..]);
        }

        self.chorus.process(left, right, self.params.chorus);
        self.delay.process(left, right, self.params.delay, self.tempo);
        self.reverb.process(left, right, self.params.reverb);

        // Output level, then a soft clip so big chords can't run away.
        self.gain.set_target(db_to_gain(self.params.volume_db));
        for (l, r) in left.iter_mut().zip(right.iter_mut()) {
            let gain = self.gain.next();
            *l = (*l * gain).tanh();
            *r = (*r * gain).tanh();
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    const SR: f32 = 48000.0;

    struct Rendered {
        peak: f32,
        rms_left: f32,
        rms_right: f32,
        finite: bool,
    }

    fn render(engine: &mut Engine, seconds: f32) -> Rendered {
        let frames = (seconds * SR) as usize;
        let mut left = vec![0.0; frames];
        let mut right = vec![0.0; frames];
        // Odd-sized chunks, as an audio device might ask for.
        for (l, r) in left.chunks_mut(441).zip(right.chunks_mut(441)) {
            engine.process(l, r);
        }
        let rms = |buffer: &[f32]| (buffer.iter().map(|s| s * s).sum::<f32>() / frames.max(1) as f32).sqrt();
        Rendered {
            peak: left.iter().chain(&right).fold(0.0f32, |peak, s| peak.max(s.abs())),
            rms_left: rms(&left),
            rms_right: rms(&right),
            finite: left.iter().chain(&right).all(|s| s.is_finite()),
        }
    }

    fn key(engine: &mut Engine, note: u8, down: bool) {
        let event = if down { KeyEvent::Down { note, velocity: 100 } } else { KeyEvent::Up { note } };
        engine.handle(Msg::Key(event));
    }

    #[test]
    fn silent_until_played_and_after_release() {
        let mut engine = Engine::new(SR);
        assert!(render(&mut engine, 0.2).peak < 1.0e-6);

        key(&mut engine, 60, true);
        let playing = render(&mut engine, 0.6);
        assert!(playing.peak > 0.02 && playing.peak <= 1.0, "peak {}", playing.peak);
        assert!(engine.display().chord.is_some());

        key(&mut engine, 60, false);
        render(&mut engine, 8.0);
        assert!(render(&mut engine, 0.2).peak < 1.0e-3);
        assert_eq!(engine.synth.active_voices(), 0);
    }

    #[test]
    fn every_sound_plays_balanced_and_in_range() {
        for (index, sound) in SOUNDS.iter().enumerate() {
            let mut engine = Engine::new(SR);
            engine.handle(Msg::Params(Params { sound: index, ..Params::default() }));
            key(&mut engine, 64, true);
            let r = render(&mut engine, 0.64);
            println!("{:<12} peak {:.3}  rms L {:.3} R {:.3}", sound.name, r.peak, r.rms_left, r.rms_right);

            assert!(r.finite, "{}", sound.name);
            assert!(r.peak > 0.02 && r.peak <= 1.0, "{} peak {}", sound.name, r.peak);
            assert!(r.rms_left > 0.03 && r.rms_left < 0.14, "{} level {}", sound.name, r.rms_left);
            assert!(
                r.rms_left < r.rms_right * 1.5 && r.rms_right < r.rms_left * 1.5,
                "{} is lopsided: {} vs {}",
                sound.name,
                r.rms_left,
                r.rms_right
            );
        }
    }

    #[test]
    fn decaying_sounds_ring_out_after_release() {
        // Glass has no sustain and a 1.3 second release: letting go early must not cut it dead.
        let mut engine = Engine::new(SR);
        let glass = sound_index("Glass").unwrap();
        engine.handle(Msg::Params(Params { sound: glass, reverb: 0.0, chorus: 0.0, ..Params::default() }));
        key(&mut engine, 60, true);
        render(&mut engine, 0.1);
        key(&mut engine, 60, false);
        render(&mut engine, 0.1);
        let tail = render(&mut engine, 0.2);
        assert!(tail.peak > 0.01, "tail peak {}", tail.peak);

        render(&mut engine, 3.0);
        assert_eq!(engine.synth.active_voices(), 0);
    }

    #[test]
    fn many_notes_never_run_out_of_voices_or_clip() {
        let mut engine = Engine::new(SR);
        engine.handle(Msg::Params(Params {
            sound: sound_index("Warm Pad").unwrap(),
            ext_min7: true,
            ext_9: true,
            volume_db: 6.0,
            ..Params::default()
        }));

        let mut worst = Rendered { peak: 0.0, rms_left: 0.0, rms_right: 0.0, finite: true };
        for i in 0..60u8 {
            key(&mut engine, 50 + (i * 7) % 36, true);
            let r = render(&mut engine, 0.08);
            worst.peak = worst.peak.max(r.peak);
            worst.finite &= r.finite;
            key(&mut engine, 50 + (i * 7) % 36, false);
        }

        assert!(worst.finite);
        assert!(worst.peak <= 1.0);
        assert!(engine.synth.active_voices() <= crate::synth::NUM_VOICES);
    }

    #[test]
    fn params_round_trip_through_json() {
        let params = Params {
            sound: sound_index("FM Bells").unwrap(),
            quality: Quality::Minor,
            ext_9: true,
            mode: PlayMode::Arp,
            arp_rate: ArpRate::EighthTriplet,
            scale: Scale::Dorian,
            ..Params::default()
        };
        let json = serde_json::to_string(&params).unwrap();
        assert!(json.contains("\"FM Bells\""));
        assert_eq!(serde_json::from_str::<Params>(&json).unwrap(), params);

        // Missing and unknown fields fall back to defaults rather than failing.
        let partial: Params = serde_json::from_str(r#"{ "sound": "No Such Sound", "reverb": 0.9 }"#).unwrap();
        assert_eq!(partial, Params { reverb: 0.9, ..Params::default() });
    }
}

#[cfg(test)]
mod progression_tests {
    use super::*;
    use crate::key::PROGRESSIONS;

    #[test]
    fn a_progression_plays_its_chords_in_key() {
        let mut engine = Engine::new(48_000.0);
        let params = Params { key_lock: true, reverb: 0.0, chorus: 0.0, ..Params::default() };
        engine.handle(Msg::Params(params));
        engine.handle(Msg::Tempo(240.0)); // one bar a second
        engine.handle(Msg::Progression(Some(PROGRESSIONS[0].steps(0, Scale::Major))));

        let (mut left, mut right) = (vec![0.0f32; 24_000], vec![0.0f32; 24_000]);
        let mut chords = Vec::new();
        let mut steps = Vec::new();
        for _ in 0..8 {
            engine.process(&mut left, &mut right);
            assert!(left.iter().any(|s| s.abs() > 0.01), "the progression is audible");
            let display = engine.display();
            chords.push(display.chord.map(|(root, mask)| crate::chord::chord_name(root, mask)).unwrap_or_default());
            steps.push(display.progression_step);
        }
        // Two readings per bar: C, G, Am, F.
        assert_eq!(chords, ["C", "C", "G", "G", "Am", "Am", "F", "F"]);
        assert_eq!(steps, [Some(0), Some(0), Some(1), Some(1), Some(2), Some(2), Some(3), Some(3)]);

        engine.handle(Msg::Progression(None));
        for _ in 0..12 {
            engine.process(&mut left, &mut right);
        }
        assert_eq!(engine.display().chord, None);
        assert_eq!(engine.display().progression_step, None);
        assert!(left.iter().all(|s| s.abs() < 1.0e-3), "silent after stopping");
    }

    #[test]
    fn a_rhythm_leaves_gaps_between_its_hits() {
        let mut engine = Engine::new(48_000.0);
        engine.handle(Msg::Params(Params { key_lock: true, reverb: 0.0, chorus: 0.0, delay: 0.0, ..Params::default() }));
        engine.handle(Msg::Tempo(120.0)); // a sixteenth is 6000 samples
        engine.handle(Msg::Rhythm(crate::key::rhythm_index("offbeats").unwrap()));
        engine.handle(Msg::Progression(Some(PROGRESSIONS[0].steps(0, Scale::Major))));

        // Offbeats: nothing on the beat, the chord on the "and".
        let (mut left, mut right) = (vec![0.0f32; 6_000], vec![0.0f32; 6_000]);
        let mut heard = Vec::new();
        let mut held = Vec::new();
        for _ in 0..8 {
            engine.process(&mut left, &mut right);
            heard.push(left.iter().any(|s| s.abs() > 0.01));
            held.push(engine.display().chord.is_some());
            assert_eq!(engine.display().progression_step, Some(0), "the bar stays lit between hits");
        }
        assert_eq!(heard[..3], [false, false, true], "silent until the first offbeat");
        assert_eq!(held, [false, false, true, false, false, false, true, false], "the key is down for the hit only");

        // Stopping between hits still makes hand-played keys plain triads.
        engine.handle(Msg::Progression(None));
        engine.process(&mut left, &mut right);
        assert_eq!(engine.display().progression_step, None);
    }

    #[test]
    fn a_progression_brings_its_sevenths_and_ninths() {
        let mut engine = Engine::new(48_000.0);
        engine.handle(Msg::Params(Params { key_lock: true, reverb: 0.0, chorus: 0.0, ..Params::default() }));
        engine.handle(Msg::Tempo(240.0)); // one bar a second
        let neo = &PROGRESSIONS[crate::key::progression_index("rnb-neo").unwrap()];
        engine.handle(Msg::Progression(Some(neo.steps(0, Scale::Major))));

        let (mut left, mut right) = (vec![0.0f32; 24_000], vec![0.0f32; 24_000]);
        let mut chords = Vec::new();
        for _ in 0..4 {
            engine.process(&mut left, &mut right);
            engine.process(&mut left, &mut right);
            chords.push(engine.display().chord.map(|(root, mask)| crate::chord::chord_name(root, mask)).unwrap_or_default());
        }
        assert_eq!(chords, ["Dm9", "G7", "Cmaj9", "Fmaj7"]);

        // Once it stops, keys played by hand are plain again.
        engine.handle(Msg::Progression(None));
        engine.process(&mut left, &mut right);
        engine.handle(Msg::Key(KeyEvent::Down { note: 62, velocity: 100 }));
        engine.process(&mut left, &mut right);
        assert_eq!(engine.display().chord.map(|(root, mask)| crate::chord::chord_name(root, mask)).as_deref(), Some("Dm"));
    }

    #[test]
    fn a_chord_of_the_progression_can_be_held_from_the_window() {
        use crate::chord::{EXT_9, EXT_MIN7};
        let mut engine = Engine::new(48_000.0);
        engine.handle(Msg::Params(Params { key_lock: true, reverb: 0.0, chorus: 0.0, delay: 0.0, ..Params::default() }));
        let neo = &PROGRESSIONS[crate::key::progression_index("rnb-neo").unwrap()];
        let steps = neo.steps(0, Scale::Major);
        let name = |engine: &Engine| engine.display().chord.map(|(root, mask)| crate::chord::chord_name(root, mask)).unwrap_or_default();
        let (mut left, mut right) = (vec![0.0f32; 4_800], vec![0.0f32; 4_800]);

        // Held on its own: the chord with its ninth, and audible.
        engine.handle(Msg::Audition(Some(steps.get(2))));
        engine.process(&mut left, &mut right);
        assert_eq!(name(&engine), "Cmaj9");
        assert!(left.iter().any(|s| s.abs() > 0.01));
        engine.handle(Msg::Audition(None));
        engine.process(&mut left, &mut right);
        assert_eq!(engine.display().chord, None);

        // Keys played by hand are plain again afterwards.
        engine.handle(Msg::Key(KeyEvent::Down { note: 60, velocity: 100 }));
        engine.process(&mut left, &mut right);
        assert_eq!(name(&engine), "C");
        engine.handle(Msg::Key(KeyEvent::Up { note: 60 }));
        engine.process(&mut left, &mut right);

        // A key held by hand is not let go by pressing and releasing the pill of the same chord.
        engine.handle(Msg::Key(KeyEvent::Down { note: 62, velocity: 100 }));
        engine.process(&mut left, &mut right);
        assert_eq!(name(&engine), "Dm");
        engine.handle(Msg::Audition(Some(steps.get(0))));
        engine.process(&mut left, &mut right);
        assert_eq!(name(&engine), "Dm9");
        engine.handle(Msg::Audition(None));
        engine.process(&mut left, &mut right);
        assert_eq!(name(&engine), "Dm", "the held key still sounds, plain again");
        assert!(left.iter().any(|s| s.abs() > 0.01));
        engine.handle(Msg::Key(KeyEvent::Up { note: 62 }));
        engine.process(&mut left, &mut right);
        assert_eq!(engine.display().chord, None);
        engine.handle(Msg::Key(KeyEvent::Down { note: 62, velocity: 100 }));
        engine.process(&mut left, &mut right);
        assert_eq!(name(&engine), "Dm", "pressed again it is plain");
        engine.handle(Msg::Key(KeyEvent::Up { note: 62 }));
        engine.process(&mut left, &mut right);

        // Pressed while the progression plays that very chord: the progression stops and the chord stays down.
        engine.handle(Msg::Progression(Some(steps)));
        engine.process(&mut left, &mut right);
        assert_eq!((name(&engine).as_str(), engine.display().progression_step), ("Dm9", Some(0)));
        assert_eq!(steps.get(0), (62, EXT_MIN7 | EXT_9));
        engine.handle(Msg::Audition(Some(steps.get(0))));
        for _ in 0..3 {
            engine.process(&mut left, &mut right);
            assert_eq!((name(&engine).as_str(), engine.display().progression_step), ("Dm9", None));
        }

        // Straight on to another chord, then let go.
        engine.handle(Msg::Audition(Some(steps.get(1))));
        engine.process(&mut left, &mut right);
        assert_eq!(name(&engine), "G7");
        engine.handle(Msg::Audition(None));
        engine.process(&mut left, &mut right);
        assert_eq!(engine.display().chord, None);
    }
}
