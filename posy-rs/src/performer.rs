//! Turns incoming keys into outgoing chord notes: tracks the held root key and
//! the chord keyswitches, and plays the chord as a block, a strum or an arpeggio.

use crate::chord::{build_chord, Chord, ChordSpec, Quality, MAX_NOTES};
use serde::{Deserialize, Serialize};

#[derive(Clone, Copy, Debug, PartialEq, Eq, Default, Serialize, Deserialize)]
pub enum PlayMode {
    #[default]
    Chord,
    Strum,
    Arp,
}

impl PlayMode {
    pub const ALL: [PlayMode; 3] = [PlayMode::Chord, PlayMode::Strum, PlayMode::Arp];

    pub fn label(self) -> &'static str {
        match self {
            PlayMode::Chord => "Chord",
            PlayMode::Strum => "Strum",
            PlayMode::Arp => "Arp",
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq, Default, Serialize, Deserialize)]
pub enum ArpPattern {
    #[default]
    Up,
    Down,
    UpDown,
    Random,
}

impl ArpPattern {
    pub const ALL: [ArpPattern; 4] = [ArpPattern::Up, ArpPattern::Down, ArpPattern::UpDown, ArpPattern::Random];

    pub fn label(self) -> &'static str {
        match self {
            ArpPattern::Up => "Up",
            ArpPattern::Down => "Down",
            ArpPattern::UpDown => "Up-down",
            ArpPattern::Random => "Random",
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct PerformSettings {
    /// `root` is ignored: it comes from the keys.
    pub spec: ChordSpec,
    pub mode: PlayMode,
    /// Delay between strummed notes.
    pub strum_ms: f32,
    pub arp_pattern: ArpPattern,
    /// Arp step length in quarter notes.
    pub arp_step_beats: f64,
    pub arp_octaves: u32,
    /// The low octave picks the chord type.
    pub keyswitches: bool,
}

impl Default for PerformSettings {
    fn default() -> Self {
        Self {
            spec: ChordSpec::default(),
            mode: PlayMode::Chord,
            strum_ms: 35.0,
            arp_pattern: ArpPattern::Up,
            arp_step_beats: 0.5,
            arp_octaves: 1,
            keyswitches: true,
        }
    }
}

/// What comes in: keys, and the chord pads held from the screen or computer keyboard.
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum KeyEvent {
    Down { note: u8, velocity: u8 },
    Up { note: u8 },
    /// The same, for keys the app presses itself (a playing progression, a chord held from the
    /// window). They are counted apart from keys played by hand, so letting one go does not let
    /// go of the same key held the other way.
    OwnDown { note: u8, velocity: u8 },
    OwnUp { note: u8 },
    /// Pad index: 0..3 = Maj, Min, Sus, Dim; 4..7 = 6, m7, M7, 9.
    Pad { index: usize, down: bool },
    /// What a playing progression adds to the chords from here on (EXT_ bits).
    /// The next key press picks it up; a chord that is already held is left as it is.
    Colour { extensions: u32 },
    AllOff,
}

/// What goes out to the synth.
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum NoteEvent {
    On { note: u8, velocity: u8 },
    Off { note: u8 },
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Timed<T> {
    /// Sample offset within the block.
    pub time: usize,
    pub event: T,
}

/// The keys that act as chord keyswitches when enabled (C2..C3, white keys).
pub const KEYSWITCH_LOW: u8 = 36;
pub const KEYSWITCH_HIGH: u8 = 48;
pub const KEYSWITCH_NOTES: [u8; 8] = [36, 38, 40, 41, 43, 45, 47, 48];

/// Index into KEYSWITCH_NOTES for a note. Order: Maj, Min, Sus, Dim, 6, m7, M7, 9.
pub fn keyswitch_index(note: u8) -> Option<usize> {
    KEYSWITCH_NOTES.iter().position(|&n| n == note)
}

#[derive(Clone, Copy, Default)]
struct Root {
    note: u8,
    velocity: u8,
    /// Who holds it: BY_HAND, BY_APP or both.
    holders: u8,
}

const BY_HAND: u8 = 1;
const BY_APP: u8 = 2;

#[derive(Clone, Copy, Default)]
struct Pending {
    note: u8,
    velocity: u8,
    delay: usize,
}

/// What the screen shows about the performer.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Display {
    /// The chord for the held key, if one is held: (root pitch class, interval mask).
    pub chord: Option<(i32, u32)>,
    /// One bit per MIDI note currently sounding.
    pub sounding: u128,
    /// One bit per held pad or keyswitch.
    pub held_pads: u32,
    /// One bit per held root key.
    pub held_keys: u128,
    /// The step of the progression being played, if one is.
    pub progression_step: Option<usize>,
}

pub struct Performer {
    settings: PerformSettings,
    sample_rate: f64,
    step_samples: f64,

    roots: Vec<Root>,
    keyswitch_mask: u32,
    pad_mask: u32,
    progression_extensions: u32,
    quality_stack: Vec<usize>,

    chord: Chord,
    velocity: u8,

    /// Note is sounding at the output.
    on: [bool; 128],
    /// Note is held by the chord / strum / bass logic.
    sustained: [bool; 128],

    pending: Vec<Pending>,

    arp_notes: Vec<u8>,
    arp_running: bool,
    arp_counter: usize,
    arp_note: Option<u8>,
    arp_last_index: Option<usize>,
    arp_to_next: f64,
    arp_gate: f64,
    random_state: u32,
}

const MAX_ROOTS: usize = 16;

impl Default for Performer {
    fn default() -> Self {
        Self::new()
    }
}

impl Performer {
    pub fn new() -> Self {
        Self {
            settings: PerformSettings::default(),
            sample_rate: 44100.0,
            step_samples: 11025.0,
            roots: Vec::with_capacity(MAX_ROOTS),
            keyswitch_mask: 0,
            progression_extensions: 0,
            pad_mask: 0,
            quality_stack: Vec::with_capacity(8),
            chord: Chord::default(),
            velocity: 100,
            on: [false; 128],
            sustained: [false; 128],
            pending: Vec::with_capacity(MAX_NOTES),
            arp_notes: Vec::with_capacity(MAX_NOTES * 3),
            arp_running: false,
            arp_counter: 0,
            arp_note: None,
            arp_last_index: None,
            arp_to_next: 0.0,
            arp_gate: 0.0,
            random_state: 0x2545_f491,
        }
    }

    pub fn display(&self) -> Display {
        let mut sounding = 0u128;
        for (note, &is_on) in self.on.iter().enumerate() {
            if is_on {
                sounding |= 1 << note;
            }
        }
        Display {
            chord: (!self.roots.is_empty()).then_some((self.chord.root_pitch_class, self.chord.interval_mask)),
            sounding,
            held_pads: self.keyswitch_mask | self.pad_mask,
            held_keys: self.roots.iter().fold(0, |mask, root| mask | (1 << root.note)),
            progression_step: None,
        }
    }

    /// Reads keys from `input` and appends chord notes to `out`.
    pub fn process(
        &mut self,
        input: &[Timed<KeyEvent>],
        out: &mut Vec<Timed<NoteEvent>>,
        num_samples: usize,
        sample_rate: f64,
        bpm: f64,
        new_settings: &PerformSettings,
    ) {
        self.sample_rate = if sample_rate > 0.0 { sample_rate } else { 44100.0 };
        let tempo = if bpm > 1.0 { bpm } else { 120.0 };
        self.step_samples = (60.0 / tempo * new_settings.arp_step_beats * self.sample_rate).max(1.0);

        if self.settings != *new_settings {
            let keyswitches_changed = new_settings.keyswitches != self.settings.keyswitches;
            let restart = keyswitches_changed || new_settings.mode != self.settings.mode;
            self.settings = *new_settings;

            if restart {
                self.stop_everything(out, 0);

                if keyswitches_changed {
                    // Keys change meaning when the keyswitch zone turns on or off, so
                    // forget what was held rather than risk a stuck chord.
                    self.roots.clear();
                    self.keyswitch_mask = 0;
                    let pad_mask = self.pad_mask;
                    self.quality_stack.retain(|&index| pad_mask & (1 << index) != 0);
                }
            }

            self.refresh(out, 0, restart);
        }

        let mut position = 0;
        let last = num_samples.saturating_sub(1);

        for timed in input {
            let time = timed.time.min(last).max(position);
            self.advance(out, position, time);
            position = time;
            self.handle(timed.event, out, position);
        }

        self.advance(out, position, num_samples);
    }

    fn handle(&mut self, event: KeyEvent, out: &mut Vec<Timed<NoteEvent>>, time: usize) {
        match event {
            KeyEvent::Down { note, velocity } => self.key(note, Some(velocity), BY_HAND, out, time),
            KeyEvent::Up { note } => self.key(note, None, BY_HAND, out, time),
            KeyEvent::OwnDown { note, velocity } => self.key(note, Some(velocity), BY_APP, out, time),
            KeyEvent::OwnUp { note } => self.key(note, None, BY_APP, out, time),
            KeyEvent::Pad { index, down } => {
                if index < 8 {
                    if down {
                        self.pad_mask |= 1 << index;
                    } else {
                        self.pad_mask &= !(1 << index);
                    }
                    self.pad_changed(index, down);
                    self.refresh(out, time, false);
                }
            }
            KeyEvent::Colour { extensions } => self.progression_extensions = extensions & 0xf,
            KeyEvent::AllOff => {
                self.roots.clear();
                self.keyswitch_mask = 0;
                self.pad_mask = 0;
                self.quality_stack.clear();
                self.stop_everything(out, time);
                self.chord = Chord::default();
            }
        }
    }

    /// Keeps the held quality pads in press order: the newest one wins.
    fn pad_changed(&mut self, index: usize, down: bool) {
        if index >= 4 {
            return;
        }
        let still_held = (self.keyswitch_mask | self.pad_mask) & (1 << index) != 0;
        self.quality_stack.retain(|&i| i != index);
        if down || still_held {
            self.quality_stack.push(index);
        }
    }

    fn key(&mut self, note: u8, velocity: Option<u8>, holder: u8, out: &mut Vec<Timed<NoteEvent>>, time: usize) {
        let note = note.min(127);
        let down = velocity.is_some();

        if self.settings.keyswitches && (KEYSWITCH_LOW..=KEYSWITCH_HIGH).contains(&note) {
            let Some(index) = keyswitch_index(note) else { return };
            if down {
                self.keyswitch_mask |= 1 << index;
            } else {
                self.keyswitch_mask &= !(1 << index);
            }
            self.pad_changed(index, down);
            self.refresh(out, time, false);
            return;
        }

        // A key can be held by hand and by the app at once. It stays down until both let go.
        let mut holders = 0;
        self.roots.retain_mut(|root| {
            if root.note != note {
                return true;
            }
            if down {
                holders = root.holders; // pressed again: it moves to the top
                return false;
            }
            root.holders &= !holder;
            root.holders != 0 // still held the other way
        });

        if let Some(velocity) = velocity {
            if self.roots.len() == MAX_ROOTS {
                self.roots.remove(0);
            }
            self.roots.push(Root { note, velocity: velocity.clamp(1, 127), holders: holders | holder });
        }

        self.refresh(out, time, down);
    }

    fn advance(&mut self, out: &mut Vec<Timed<NoteEvent>>, from: usize, to: usize) {
        if to <= from {
            return;
        }
        let n = to - from;

        // Strummed notes that are due in this stretch.
        let mut i = 0;
        while i < self.pending.len() {
            let p = self.pending[i];
            if p.delay < n {
                self.note_on(out, p.note, p.velocity, from + p.delay);
                self.sustained[p.note as usize] = true;
                self.pending.remove(i);
            } else {
                self.pending[i].delay -= n;
                i += 1;
            }
        }

        if !self.arp_running {
            return;
        }

        let mut remaining = n as f64;
        let mut offset = 0.0;

        loop {
            let next = if self.arp_note.is_some() { self.arp_gate.min(self.arp_to_next) } else { self.arp_to_next };

            if next >= remaining {
                self.arp_gate -= remaining;
                self.arp_to_next -= remaining;
                break;
            }

            let step = next.max(0.0);
            offset += step;
            remaining -= step;
            self.arp_gate -= step;
            self.arp_to_next -= step;

            let time = (from + offset as usize).min(to - 1);

            if let Some(note) = self.arp_note {
                if self.arp_gate <= 1.0e-6 {
                    if !self.sustained[note as usize] {
                        self.note_off(out, note, time);
                    }
                    self.arp_note = None;
                }
            }

            if self.arp_to_next <= 1.0e-6 {
                self.arp_step(out, time);
                self.arp_to_next += self.step_samples;
            }
        }
    }

    fn effective_quality(&self) -> Quality {
        match self.quality_stack.last() {
            Some(0) => Quality::Major,
            Some(1) => Quality::Minor,
            Some(2) => Quality::Sus,
            Some(_) => Quality::Dim,
            None => self.settings.spec.quality,
        }
    }

    fn effective_extensions(&self) -> u32 {
        // Pads 4..7 line up with the EXT_ bits.
        self.settings.spec.extensions | (((self.keyswitch_mask | self.pad_mask) >> 4) & 0xf) | self.progression_extensions
    }

    fn refresh(&mut self, out: &mut Vec<Timed<NoteEvent>>, time: usize, retrigger: bool) {
        if let Some(root) = self.roots.last().copied() {
            let spec = ChordSpec {
                root: root.note as i32,
                quality: self.effective_quality(),
                extensions: self.effective_extensions(),
                ..self.settings.spec
            };
            self.chord = build_chord(&spec);
            self.velocity = root.velocity;
        } else {
            self.chord = Chord::default();
        }

        let chord = self.chord;
        let mode = self.settings.mode;

        // In arp mode only the bass note is held; the rest of the chord is arpeggiated.
        let mut target = [false; 128];
        for &note in chord.notes() {
            if mode != PlayMode::Arp || Some(note) == chord.bass_note {
                target[note as usize] = true;
            }
        }

        for note in 0..128u8 {
            if self.sustained[note as usize] && !target[note as usize] {
                self.sustained[note as usize] = false;
                self.note_off(out, note, time);
            }
        }

        if mode == PlayMode::Strum && retrigger {
            self.pending.clear();
            let gap = ((self.settings.strum_ms as f64 * 0.001 * self.sample_rate) as usize).max(1);

            for (i, &note) in chord.notes().iter().enumerate() {
                let note = note as u8;
                if i == 0 {
                    self.note_on(out, note, self.velocity, time);
                    self.sustained[note as usize] = true;
                } else {
                    self.pending.push(Pending { note, velocity: self.velocity, delay: i * gap });
                }
            }
        } else {
            // Forget strummed notes that are no longer part of the chord.
            self.pending.retain(|p| target[p.note as usize]);

            for note in 0..128u8 {
                if !target[note as usize] || self.pending.iter().any(|p| p.note == note) {
                    continue;
                }
                if retrigger || !self.sustained[note as usize] {
                    self.note_on(out, note, self.velocity, time);
                    self.sustained[note as usize] = true;
                }
            }
        }

        if mode == PlayMode::Arp {
            self.rebuild_arp_notes();

            if self.arp_notes.is_empty() {
                self.stop_arp(out, time);
            } else if !self.arp_running {
                self.arp_running = true;
                self.arp_counter = 0;
                self.arp_last_index = None;
                self.arp_step(out, time);
                self.arp_to_next = self.step_samples;
            }
        }
    }

    fn stop_everything(&mut self, out: &mut Vec<Timed<NoteEvent>>, time: usize) {
        for note in 0..128u8 {
            self.note_off(out, note, time);
        }
        self.sustained = [false; 128];
        self.pending.clear();
        self.arp_running = false;
        self.arp_note = None;
    }

    fn note_on(&mut self, out: &mut Vec<Timed<NoteEvent>>, note: u8, velocity: u8, time: usize) {
        if note > 127 {
            return;
        }
        if self.on[note as usize] {
            out.push(Timed { time, event: NoteEvent::Off { note } });
        }
        out.push(Timed { time, event: NoteEvent::On { note, velocity: velocity.clamp(1, 127) } });
        self.on[note as usize] = true;
    }

    fn note_off(&mut self, out: &mut Vec<Timed<NoteEvent>>, note: u8, time: usize) {
        if note > 127 || !self.on[note as usize] {
            return;
        }
        out.push(Timed { time, event: NoteEvent::Off { note } });
        self.on[note as usize] = false;
    }

    fn rebuild_arp_notes(&mut self) {
        self.arp_notes.clear();
        let octaves = self.settings.arp_octaves.clamp(1, 3) as i32;

        for octave in 0..octaves {
            for &note in self.chord.notes() {
                if Some(note) == self.chord.bass_note {
                    continue;
                }
                let shifted = note + 12 * octave;
                if shifted <= 127 && self.arp_notes.len() < self.arp_notes.capacity() {
                    self.arp_notes.push(shifted as u8);
                }
            }
        }
    }

    fn arp_step(&mut self, out: &mut Vec<Timed<NoteEvent>>, time: usize) {
        if let Some(note) = self.arp_note.take() {
            if !self.sustained[note as usize] {
                self.note_off(out, note, time);
            }
        }

        let n = self.arp_notes.len();
        if n == 0 {
            return;
        }

        let index = match self.settings.arp_pattern {
            ArpPattern::Up => self.arp_counter % n,
            ArpPattern::Down => n - 1 - self.arp_counter % n,
            ArpPattern::UpDown => {
                if n > 1 {
                    let period = 2 * n - 2;
                    let k = self.arp_counter % period;
                    if k < n {
                        k
                    } else {
                        period - k
                    }
                } else {
                    0
                }
            }
            ArpPattern::Random => {
                self.random_state = self.random_state.wrapping_mul(1_664_525).wrapping_add(1_013_904_223);
                let mut index = (self.random_state >> 16) as usize % n;
                if n > 1 && Some(index) == self.arp_last_index {
                    index = (index + 1) % n;
                }
                index
            }
        };

        self.arp_counter = (self.arp_counter + 1) % (1 << 24);
        self.arp_last_index = Some(index);
        let note = self.arp_notes[index];
        self.arp_note = Some(note);
        self.note_on(out, note, self.velocity, time);
        self.arp_gate = self.step_samples * 0.8;
    }

    fn stop_arp(&mut self, out: &mut Vec<Timed<NoteEvent>>, time: usize) {
        if let Some(note) = self.arp_note.take() {
            if !self.sustained[note as usize] {
                self.note_off(out, note, time);
            }
        }
        self.arp_running = false;
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::chord::{Spread, VoicingMode};

    #[derive(Default)]
    struct Harness {
        performer: Performer,
        settings: PerformSettings,
        input: Vec<Timed<KeyEvent>>,
        events: Vec<(usize, NoteEvent)>,
        sounding: Vec<u8>,
        clock: usize,
        double_on: bool,
        off_without_on: bool,
    }

    impl Harness {
        fn press(&mut self, note: u8) {
            self.press_at(note, 0);
        }
        fn press_at(&mut self, note: u8, time: usize) {
            self.input.push(Timed { time, event: KeyEvent::Down { note, velocity: 100 } });
        }
        fn release(&mut self, note: u8) {
            self.release_at(note, 0);
        }
        fn release_at(&mut self, note: u8, time: usize) {
            self.input.push(Timed { time, event: KeyEvent::Up { note } });
        }
        fn pad(&mut self, index: usize, down: bool) {
            self.input.push(Timed { time: 0, event: KeyEvent::Pad { index, down } });
        }

        fn run(&mut self, num_samples: usize) {
            let mut out = Vec::new();
            self.input.sort_by_key(|t| t.time);
            self.performer.process(&self.input, &mut out, num_samples, 48000.0, 120.0, &self.settings);
            self.input.clear();

            for timed in out {
                match timed.event {
                    NoteEvent::On { note, .. } => {
                        self.double_on |= self.sounding.contains(&note);
                        self.sounding.push(note);
                    }
                    NoteEvent::Off { note } => {
                        self.off_without_on |= !self.sounding.contains(&note);
                        self.sounding.retain(|&n| n != note);
                    }
                }
                self.events.push((self.clock + timed.time, timed.event));
            }

            self.sounding.sort_unstable();
            self.clock += num_samples;
        }

        fn note_ons(&self) -> Vec<(usize, u8)> {
            self.events
                .iter()
                .filter_map(|&(time, event)| match event {
                    NoteEvent::On { note, .. } => Some((time, note)),
                    NoteEvent::Off { .. } => None,
                })
                .collect()
        }
    }

    #[test]
    fn one_key_plays_a_chord() {
        let mut h = Harness::default();
        h.press(60);
        h.run(512);
        assert_eq!(h.sounding, [36, 55, 60, 64]);
        assert!(h.performer.display().chord.is_some());

        h.release(60);
        h.run(512);
        assert!(h.sounding.is_empty());
        assert!(h.performer.display().chord.is_none());
    }

    #[test]
    fn keyswitches_change_the_chord() {
        let mut h = Harness::default();
        h.press(38); // Min
        h.run(256);
        assert!(h.sounding.is_empty(), "a keyswitch makes no sound by itself");

        h.press(60);
        h.run(256);
        assert_eq!(h.sounding, [36, 55, 60, 63]);

        let before = h.events.len();
        h.release(38);
        h.run(256);
        assert_eq!(h.sounding, [36, 55, 60, 64]);
        assert_eq!(h.events.len() - before, 2, "only the changed note is re-played");

        h.press(45); // m7
        h.press(48); // 9
        h.run(256);
        assert_eq!(h.sounding, [36, 55, 58, 60, 62, 64]);

        h.release(45);
        h.release(48);
        h.release(60);
        h.run(256);
        assert!(h.sounding.is_empty());
    }

    #[test]
    fn pads_work_with_keyswitches_off() {
        let mut h = Harness::default();
        h.settings.keyswitches = false;
        h.pad(1, true); // Min
        h.pad(5, true); // m7
        h.press(60);
        h.run(256);
        assert_eq!(h.sounding, [36, 55, 58, 60, 63]);
        assert_eq!(h.performer.display().held_pads, 0b10_0010);

        h.pad(1, false);
        h.pad(5, false);
        h.run(256);
        assert_eq!(h.sounding, [36, 55, 60, 64]);

        h.release(60);
        h.press(38);
        h.run(256);
        assert!(!h.sounding.is_empty(), "with keyswitches off the low keys play chords");
        h.release(38);
        h.run(256);
        assert!(h.sounding.is_empty());
    }

    #[test]
    fn a_key_held_by_hand_and_by_the_app_sounds_until_both_let_go() {
        let mut h = Harness::default();
        let own = |h: &mut Harness, down: bool| {
            let event = if down { KeyEvent::OwnDown { note: 60, velocity: 96 } } else { KeyEvent::OwnUp { note: 60 } };
            h.input.push(Timed { time: 0, event });
            h.run(256);
        };
        h.press(60);
        h.run(256);
        own(&mut h, true);
        own(&mut h, false);
        assert!(!h.sounding.is_empty(), "the hand still holds it");
        h.release(60);
        h.run(256);
        assert!(h.sounding.is_empty());

        // The other way round.
        own(&mut h, true);
        h.press(60);
        h.run(256);
        h.release(60);
        h.run(256);
        assert!(!h.sounding.is_empty(), "the app still holds it");
        own(&mut h, false);
        assert!(h.sounding.is_empty() && !h.double_on && !h.off_without_on);

        // Twice by hand is still one hold, and a stray release does nothing.
        h.press(60);
        h.run(256);
        h.press(60);
        h.run(256);
        h.release(60);
        h.run(256);
        assert!(h.sounding.is_empty());
        h.release(60);
        own(&mut h, false);
        assert!(h.sounding.is_empty() && !h.off_without_on);
    }

    #[test]
    fn newest_key_wins() {
        let mut h = Harness::default();
        h.settings.spec.bass = false;
        h.press(60);
        h.run(256);
        h.press(65);
        h.run(256);
        assert_eq!(h.sounding, [57, 60, 65]);
        h.release(65);
        h.run(256);
        assert_eq!(h.sounding, [55, 60, 64]);
        h.release(60);
        h.run(256);
        assert!(h.sounding.is_empty());
    }

    #[test]
    fn strum_timing() {
        let mut h = Harness::default();
        h.settings.mode = PlayMode::Strum;
        h.settings.strum_ms = 10.0; // 480 samples at 48 kHz
        h.press(60);
        for _ in 0..8 {
            h.run(256);
        }
        assert_eq!(h.note_ons(), [(0, 36), (480, 55), (960, 60), (1440, 64)]);

        h.press(62);
        h.run(100);
        h.release(62);
        h.release(60);
        h.run(2048);
        assert!(h.sounding.is_empty());
    }

    #[test]
    fn arp_timing() {
        let mut h = Harness::default();
        h.settings.mode = PlayMode::Arp;
        h.settings.arp_step_beats = 0.25; // 6000 samples at 120 bpm, 48 kHz
        h.settings.spec.bass = false;
        h.press(60);
        for _ in 0..96 {
            h.run(500);
        }

        let expected: Vec<(usize, u8)> = (0..8).map(|i| (i * 6000, [55, 60, 64][i % 3])).collect();
        assert_eq!(h.note_ons(), expected);
        assert!(h.sounding.len() <= 1);

        h.release(60);
        h.run(500);
        assert!(h.sounding.is_empty());

        h.settings.spec.bass = true;
        h.press(60);
        h.run(500);
        assert!(h.sounding.contains(&36), "the bass note holds under the arp");
        h.release(60);
        h.run(500);
        assert!(h.sounding.is_empty());
    }

    #[test]
    fn nothing_hangs_under_random_playing() {
        let mut h = Harness::default();
        let mut state = 1234u32;
        let mut random = move |n: u32| {
            state = state.wrapping_mul(1_664_525).wrapping_add(1_013_904_223);
            (state >> 8) % n
        };
        let mut held = [false; 128];
        let mut pads = [false; 8];

        for _ in 0..4000 {
            if random(4) == 0 {
                let note = 36 + random(48) as u8;
                held[note as usize] = !held[note as usize];
                let time = random(128) as usize;
                if held[note as usize] {
                    h.press_at(note, time);
                } else {
                    h.release_at(note, time);
                }
            }

            if random(12) == 0 {
                let index = random(8) as usize;
                pads[index] = !pads[index];
                h.pad(index, pads[index]);
            }

            if random(25) == 0 {
                h.settings.mode = PlayMode::ALL[random(3) as usize];
                h.settings.spec.quality = Quality::ALL[random(5) as usize];
                h.settings.spec.extensions = random(16);
                h.settings.spec.voicing = random(1000) as f32 / 999.0;
                h.settings.spec.voicing_mode = VoicingMode::ALL[random(2) as usize];
                h.settings.spec.spread = Spread::ALL[random(3) as usize];
                h.settings.spec.bass = random(2) == 0;
                h.settings.spec.key_lock = random(2) == 0;
                h.settings.arp_pattern = ArpPattern::ALL[random(4) as usize];
                h.settings.arp_octaves = 1 + random(3);
                h.settings.keyswitches = random(6) != 0;
            }

            h.run(128);
        }

        for note in 0..128u8 {
            if held[note as usize] {
                h.release(note);
            }
        }
        h.run(128);
        h.run(48000);

        assert!(h.sounding.is_empty(), "hanging notes: {:?}", h.sounding);
        assert!(!h.double_on);
        assert!(!h.off_without_on);
    }
}
