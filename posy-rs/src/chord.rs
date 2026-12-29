//! Chord engine: turns one played key plus a chord quality, extensions and
//! voicing settings into the notes of a chord.

use serde::{Deserialize, Serialize};

#[derive(Clone, Copy, Debug, PartialEq, Eq, Default, Serialize, Deserialize)]
pub enum Quality {
    /// Major, or the in-key chord when key lock is on.
    #[default]
    Auto,
    Major,
    Minor,
    Sus,
    Dim,
}

impl Quality {
    #[cfg(test)]
    pub const ALL: [Quality; 5] = [Quality::Auto, Quality::Major, Quality::Minor, Quality::Sus, Quality::Dim];
}

pub const EXT_6: u32 = 1 << 0;
pub const EXT_MIN7: u32 = 1 << 1;
pub const EXT_MAJ7: u32 = 1 << 2;
pub const EXT_9: u32 = 1 << 3;

#[derive(Clone, Copy, Debug, PartialEq, Eq, Default, Serialize, Deserialize)]
pub enum Scale {
    #[default]
    Major,
    Minor,
    Dorian,
    Mixolydian,
    Lydian,
    Phrygian,
    HarmonicMinor,
}

impl Scale {
    pub const ALL: [Scale; 7] = [
        Scale::Major,
        Scale::Minor,
        Scale::Dorian,
        Scale::Mixolydian,
        Scale::Lydian,
        Scale::Phrygian,
        Scale::HarmonicMinor,
    ];

    pub fn label(self) -> &'static str {
        match self {
            Scale::Major => "Major",
            Scale::Minor => "Minor",
            Scale::Dorian => "Dorian",
            Scale::Mixolydian => "Mixolydian",
            Scale::Lydian => "Lydian",
            Scale::Phrygian => "Phrygian",
            Scale::HarmonicMinor => "Harmonic minor",
        }
    }

    /// Semitones above the tonic for each of the seven degrees.
    pub fn steps(self) -> [i32; 7] {
        match self {
            Scale::Major => [0, 2, 4, 5, 7, 9, 11],
            Scale::Minor => [0, 2, 3, 5, 7, 8, 10],
            Scale::Dorian => [0, 2, 3, 5, 7, 9, 10],
            Scale::Mixolydian => [0, 2, 4, 5, 7, 9, 10],
            Scale::Lydian => [0, 2, 4, 6, 7, 9, 11],
            Scale::Phrygian => [0, 1, 3, 5, 7, 8, 10],
            Scale::HarmonicMinor => [0, 2, 3, 5, 7, 8, 11],
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq, Default, Serialize, Deserialize)]
pub enum VoicingMode {
    /// Chords invert on their own to stay in one register.
    #[default]
    VoiceLead,
    /// Root position on the played key; the voicing control picks an inversion.
    FollowKey,
}

impl VoicingMode {
    pub const ALL: [VoicingMode; 2] = [VoicingMode::VoiceLead, VoicingMode::FollowKey];

    pub fn label(self) -> &'static str {
        match self {
            VoicingMode::VoiceLead => "Voice-lead",
            VoicingMode::FollowKey => "Follow key",
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq, Default, Serialize, Deserialize)]
pub enum Spread {
    #[default]
    Close,
    Open,
    Wide,
}

impl Spread {
    pub const ALL: [Spread; 3] = [Spread::Close, Spread::Open, Spread::Wide];

    pub fn label(self) -> &'static str {
        match self {
            Spread::Close => "Close",
            Spread::Open => "Open",
            Spread::Wide => "Wide",
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct ChordSpec {
    /// The key that was played (MIDI note).
    pub root: i32,
    pub quality: Quality,
    /// Bitmask of the EXT_ constants.
    pub extensions: u32,
    pub key_lock: bool,
    /// 0 = C ... 11 = B
    pub key_root: i32,
    pub scale: Scale,
    pub voicing_mode: VoicingMode,
    /// 0..1: register (voice-lead) or inversion (follow key).
    pub voicing: f32,
    pub spread: Spread,
    pub bass: bool,
}

impl Default for ChordSpec {
    fn default() -> Self {
        Self {
            root: 60,
            quality: Quality::Auto,
            extensions: 0,
            key_lock: false,
            key_root: 0,
            scale: Scale::Major,
            voicing_mode: VoicingMode::VoiceLead,
            voicing: 0.5,
            spread: Spread::Close,
            bass: true,
        }
    }
}

pub const MAX_NOTES: usize = 8;

#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Chord {
    /// Ascending MIDI notes; the bass note, if any, comes first.
    notes: [i32; MAX_NOTES],
    len: usize,
    pub bass_note: Option<i32>,
    pub root_pitch_class: i32,
    /// Bit i set = an interval of i semitones above the root.
    pub interval_mask: u32,
}

impl Chord {
    pub fn notes(&self) -> &[i32] {
        &self.notes[..self.len]
    }

    #[cfg(test)]
    pub fn name(&self) -> String {
        chord_name(self.root_pitch_class, self.interval_mask)
    }

    fn push(&mut self, note: i32) {
        if self.len < MAX_NOTES && (0..=127).contains(&note) && !self.notes().contains(&note) {
            self.notes[self.len] = note;
            self.len += 1;
        }
    }
}

fn mod12(v: i32) -> i32 {
    v.rem_euclid(12)
}

/// A short list of intervals or notes, kept on the stack.
#[derive(Clone, Copy, Default)]
struct Small {
    v: [i32; MAX_NOTES],
    n: usize,
}

impl Small {
    fn push(&mut self, value: i32) {
        if self.n < MAX_NOTES && !self.v[..self.n].contains(&value) {
            self.v[self.n] = value;
            self.n += 1;
        }
    }

    fn sort(&mut self) {
        self.v[..self.n].sort_unstable();
    }

    fn as_slice(&self) -> &[i32] {
        &self.v[..self.n]
    }
}

/// Scale degree (0..6) of a pitch class in a key, if it is in the scale.
fn degree_in_scale(pitch_class: i32, key_root: i32, scale: Scale) -> Option<usize> {
    let rel = mod12(pitch_class - key_root);
    scale.steps().iter().position(|&s| s == rel)
}

/// Semitones from a scale degree up to the note `steps` scale steps above it.
fn diatonic_interval(degree: usize, steps: usize, scale: Scale) -> i32 {
    let s = scale.steps();
    let target = degree + steps;
    s[target % 7] + 12 * (target / 7) as i32 - s[degree]
}

fn literal_intervals(quality: Quality, extensions: u32) -> Small {
    let mut iv = Small::default();
    iv.push(0);
    let (third, fifth) = match quality {
        Quality::Minor => (3, 7),
        Quality::Sus => (5, 7),
        Quality::Dim => (3, 6),
        Quality::Auto | Quality::Major => (4, 7),
    };
    iv.push(third);
    iv.push(fifth);
    if extensions & EXT_6 != 0 {
        iv.push(9);
    }
    if extensions & EXT_MIN7 != 0 {
        iv.push(10);
    }
    if extensions & EXT_MAJ7 != 0 {
        iv.push(11);
    }
    if extensions & EXT_9 != 0 {
        iv.push(14);
    }
    iv
}

fn diatonic_intervals(degree: usize, scale: Scale, extensions: u32) -> Small {
    let mut iv = Small::default();
    iv.push(0);
    iv.push(diatonic_interval(degree, 2, scale));
    iv.push(diatonic_interval(degree, 4, scale));
    if extensions & EXT_6 != 0 {
        iv.push(diatonic_interval(degree, 5, scale));
    }
    if extensions & (EXT_MIN7 | EXT_MAJ7) != 0 {
        iv.push(diatonic_interval(degree, 6, scale));
    }
    if extensions & EXT_9 != 0 {
        iv.push(diatonic_interval(degree, 8, scale));
    }
    iv
}

/// Builds the chord for a spec.
pub fn build_chord(spec: &ChordSpec) -> Chord {
    let root_pc = mod12(spec.root);
    let mut chord = Chord { root_pitch_class: root_pc, ..Chord::default() };

    // 1. Which intervals make up the chord.
    let degree = if spec.key_lock { degree_in_scale(root_pc, spec.key_root, spec.scale) } else { None };
    let iv = match (spec.quality, degree) {
        (Quality::Auto, Some(degree)) => diatonic_intervals(degree, spec.scale, spec.extensions),
        _ => literal_intervals(spec.quality, spec.extensions),
    };
    for &interval in iv.as_slice() {
        chord.interval_mask |= 1 << interval;
    }

    // 2. Place those intervals on the keyboard.
    let mut notes = Small::default();
    let voicing = spec.voicing.clamp(0.0, 1.0);

    match spec.voicing_mode {
        VoicingMode::VoiceLead => {
            // Every chord tone is folded into one fixed octave, so chords invert
            // automatically and moving between them keeps the voices close together.
            let low = 43 + (voicing * 24.0).round() as i32;
            for &interval in iv.as_slice() {
                notes.push(low + mod12(spec.root + interval - low));
            }
            notes.sort();
        }
        VoicingMode::FollowKey => {
            for &interval in iv.as_slice() {
                notes.push(spec.root + interval);
            }
            notes.sort();

            let inversion = ((voicing - 0.5) * 6.0).round() as i32;
            if notes.n > 1 {
                for _ in 0..inversion.max(0) {
                    let top = notes.v[notes.n - 1];
                    let mut note = notes.v[0];
                    while note <= top {
                        note += 12;
                    }
                    notes.v[0] = note;
                    notes.sort();
                }
                for _ in 0..(-inversion).max(0) {
                    let bottom = notes.v[0];
                    let mut note = notes.v[notes.n - 1];
                    while note >= bottom {
                        note -= 12;
                    }
                    notes.v[notes.n - 1] = note;
                    notes.sort();
                }
            }
        }
    }

    // 3. Open the voicing up.
    if spec.spread != Spread::Close && notes.n >= 3 {
        let last_to_drop = if spec.spread == Spread::Wide { 0 } else { notes.n as i32 - 2 };
        let mut i = notes.n as i32 - 2;
        while i >= last_to_drop {
            notes.v[i as usize] -= 12;
            i -= 2;
        }
        if spec.spread == Spread::Wide {
            notes.v[notes.n - 1] += 12;
        }
        notes.sort();
    }

    // 4. Bass note under the chord.
    if spec.bass && notes.n > 0 {
        let mut bass = 36 + root_pc;
        while bass > notes.v[0] - 3 {
            bass -= 12;
        }
        if bass >= 21 {
            chord.bass_note = Some(bass);
            chord.push(bass);
        }
    }

    for &note in notes.as_slice() {
        chord.push(note);
    }

    chord
}

const PITCH_NAMES: [&str; 12] = ["C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"];

pub fn pitch_class_name(pitch_class: i32) -> &'static str {
    PITCH_NAMES[mod12(pitch_class) as usize]
}

/// Note name with octave, middle C = C4.
pub fn note_name(note: i32) -> String {
    format!("{}{}", pitch_class_name(note), note.div_euclid(12) - 1)
}

/// Chord symbol such as "Cm9" or "F#maj7" from a root pitch class and interval mask.
pub fn chord_name(root_pitch_class: i32, mask: u32) -> String {
    let has = |interval: u32| mask & (1 << interval) != 0;

    let root = pitch_class_name(root_pitch_class);
    let mut s = String::from(root);

    let minor = has(3);
    let major = has(4);
    let sus = has(5) && !minor && !major;
    let dim5 = has(6) && !has(7);
    let aug5 = has(8) && !has(7) && !has(6);
    let six = has(9);
    let flat6 = has(8) && !aug5;
    let min7 = has(10);
    let maj7 = has(11);
    let nine = has(14);
    let flat9 = has(13);

    let (mut six_used, mut nine_used, mut maj7_used) = (false, false, false);

    if minor && dim5 {
        if min7 {
            s += if nine { "m9b5" } else { "m7b5" };
            nine_used = nine;
        } else if maj7 {
            s += "dim(maj7)";
            maj7_used = true;
        } else if six {
            s += "dim7";
            six_used = true;
        } else {
            s += "dim";
        }
    } else {
        if minor {
            s += "m";
        }
        if aug5 {
            s += "aug";
        }

        if min7 {
            s += if nine { "9" } else { "7" };
            nine_used = nine;
        } else if maj7 {
            let core = if nine { "maj9" } else { "maj7" };
            if minor {
                s += &format!("({core})");
            } else {
                s += core;
            }
            nine_used = nine;
            maj7_used = true;
        } else if six {
            s += if nine { "6/9" } else { "6" };
            six_used = true;
            nine_used = nine;
        }

        if sus {
            s += "sus4";
        }
        if major && dim5 {
            s += "(b5)";
        }
    }

    if maj7 && !maj7_used {
        s += "(maj7)";
    }
    if six && !six_used {
        s += "(13)";
    }
    if nine && !nine_used {
        let suffix = if s == root { "add9" } else { "(add9)" };
        s += suffix;
    }
    if flat9 {
        s += "(b9)";
    }
    if flat6 {
        s += "(b6)";
    }

    s
}

#[cfg(test)]
mod tests {
    use super::*;

    fn spec() -> ChordSpec {
        ChordSpec { quality: Quality::Major, ..ChordSpec::default() }
    }

    #[test]
    fn voice_led_chords() {
        let mut s = spec();
        assert_eq!(build_chord(&s).notes(), [36, 55, 60, 64]);
        assert_eq!(build_chord(&s).name(), "C");

        s.bass = false;
        assert_eq!(build_chord(&s).notes(), [55, 60, 64]);

        s.spread = Spread::Open;
        assert_eq!(build_chord(&s).notes(), [48, 55, 64]);

        let s = ChordSpec { root: 57, quality: Quality::Minor, extensions: EXT_MIN7 | EXT_9, ..ChordSpec::default() };
        assert_eq!(build_chord(&s).notes(), [45, 55, 57, 59, 60, 64]);
        assert_eq!(build_chord(&s).name(), "Am9");
    }

    #[test]
    fn follow_key_inversions() {
        let mut s = ChordSpec {
            quality: Quality::Major,
            extensions: EXT_MAJ7,
            voicing_mode: VoicingMode::FollowKey,
            bass: false,
            ..ChordSpec::default()
        };
        assert_eq!(build_chord(&s).notes(), [60, 64, 67, 71]);
        s.voicing = 0.5 + 1.0 / 6.0;
        assert_eq!(build_chord(&s).notes(), [64, 67, 71, 72]);
        s.voicing = 0.5 - 1.0 / 6.0;
        assert_eq!(build_chord(&s).notes(), [59, 60, 64, 67]);
    }

    #[test]
    fn names() {
        let named = |quality, extensions| build_chord(&ChordSpec { quality, extensions, ..ChordSpec::default() }).name();

        assert_eq!(named(Quality::Auto, 0), "C");
        assert_eq!(named(Quality::Major, EXT_6), "C6");
        assert_eq!(named(Quality::Major, EXT_MIN7), "C7");
        assert_eq!(named(Quality::Major, EXT_MAJ7 | EXT_9), "Cmaj9");
        assert_eq!(named(Quality::Major, EXT_6 | EXT_9), "C6/9");
        assert_eq!(named(Quality::Major, EXT_9), "Cadd9");
        assert_eq!(named(Quality::Minor, 0), "Cm");
        assert_eq!(named(Quality::Minor, EXT_MAJ7), "Cm(maj7)");
        assert_eq!(named(Quality::Minor, EXT_9), "Cm(add9)");
        assert_eq!(named(Quality::Sus, 0), "Csus4");
        assert_eq!(named(Quality::Sus, EXT_MIN7), "C7sus4");
        assert_eq!(named(Quality::Dim, 0), "Cdim");
        assert_eq!(named(Quality::Dim, EXT_6), "Cdim7");
        assert_eq!(named(Quality::Dim, EXT_MIN7), "Cm7b5");
    }

    #[test]
    fn key_lock_follows_the_scale() {
        let in_key = |root, extensions, scale| {
            build_chord(&ChordSpec { root, extensions, key_lock: true, scale, ..ChordSpec::default() }).name()
        };

        let white_keys = [60, 62, 64, 65, 67, 69, 71];
        let triads = ["C", "Dm", "Em", "F", "G", "Am", "Bdim"];
        let sevenths = ["Cmaj7", "Dm7", "Em7", "Fmaj7", "G7", "Am7", "Bm7b5"];

        for i in 0..7 {
            assert_eq!(in_key(white_keys[i], 0, Scale::Major), triads[i]);
            assert_eq!(in_key(white_keys[i], EXT_MIN7, Scale::Major), sevenths[i]);
        }

        assert_eq!(in_key(66, 0, Scale::Major), "F#", "out-of-key root falls back to major");
        assert_eq!(in_key(67, 0, Scale::Minor), "Gm");
        assert_eq!(in_key(67, 0, Scale::HarmonicMinor), "G");
        assert_eq!(in_key(63, 0, Scale::HarmonicMinor), "Ebaug");

        let held = ChordSpec { root: 62, key_lock: true, quality: Quality::Major, ..ChordSpec::default() };
        assert_eq!(build_chord(&held).name(), "D", "a held chord type overrides key lock");
    }

    #[test]
    fn every_combination_is_playable() {
        for root in 0..128 {
            for quality in Quality::ALL {
                for extensions in 0..16 {
                    for voicing_mode in VoicingMode::ALL {
                        for spread in Spread::ALL {
                            for v in 0..=6 {
                                let s = ChordSpec {
                                    root,
                                    quality,
                                    extensions,
                                    voicing_mode,
                                    spread,
                                    voicing: v as f32 / 6.0,
                                    ..ChordSpec::default()
                                };
                                let chord = build_chord(&s);
                                let notes = chord.notes();
                                assert!(notes.iter().all(|n| (0..=127).contains(n)));
                                assert!(notes.windows(2).all(|w| w[0] < w[1]), "ascending: {notes:?}");
                                assert!(chord.bass_note.is_none() || chord.bass_note == notes.first().copied());
                                assert!(chord.interval_mask & 1 != 0);
                            }
                        }
                    }
                }
            }
        }
    }
}
