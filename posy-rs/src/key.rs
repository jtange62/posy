//! The key section: the chords that fit a key, where they sit on the circle of
//! fifths, a set of common progressions, the player that steps through one, and
//! the MIDI clip of one for dragging into a DAW.

use crate::chord::{build_chord, chord_name, pitch_class_name, ChordSpec, Scale, EXT_9, EXT_MIN7};
use crate::performer::{KeyEvent, Timed};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Triad {
    Major,
    Minor,
    Dim,
    Aug,
}

impl Triad {
    /// The triad in a chord, from its intervals above the root (bit i = i semitones).
    pub fn from_intervals(mask: u32) -> Option<Triad> {
        let has = |semitones: u32| mask & (1 << semitones) != 0;
        if has(4) && has(7) {
            Some(Triad::Major)
        } else if has(3) && has(7) {
            Some(Triad::Minor)
        } else if has(3) && has(6) {
            Some(Triad::Dim)
        } else if has(4) && has(8) {
            Some(Triad::Aug)
        } else {
            None
        }
    }

    fn intervals(self) -> u32 {
        match self {
            Triad::Major => 1 | 1 << 4 | 1 << 7,
            Triad::Minor => 1 | 1 << 3 | 1 << 7,
            Triad::Dim => 1 | 1 << 3 | 1 << 6,
            Triad::Aug => 1 | 1 << 4 | 1 << 8,
        }
    }
}

/// The chord built on one degree of a key.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct KeyChord {
    /// 0 = the tonic ... 6
    pub degree: usize,
    /// Pitch class of the root, 0 = C.
    pub root: i32,
    pub triad: Triad,
    /// The key to press for this chord.
    pub note: u8,
    /// EXT_ bits a progression adds (sevenths, ninths).
    pub extensions: u32,
    /// Every interval in the chord, bit i = i semitones.
    pub intervals: u32,
}

impl KeyChord {
    /// C, Dm, B°, Eb+; with extensions Dm7, Cmaj9
    pub fn name(&self) -> String {
        if self.extensions == 0 {
            triad_name(self.root, self.triad)
        } else {
            chord_name(self.root, self.intervals)
        }
    }

    /// I, ii, vii°, III+
    pub fn numeral(&self) -> String {
        const UPPER: [&str; 7] = ["I", "II", "III", "IV", "V", "VI", "VII"];
        const LOWER: [&str; 7] = ["i", "ii", "iii", "iv", "v", "vi", "vii"];
        match self.triad {
            Triad::Major => UPPER[self.degree].to_string(),
            Triad::Minor => LOWER[self.degree].to_string(),
            Triad::Dim => format!("{}°", LOWER[self.degree]),
            Triad::Aug => format!("{}+", UPPER[self.degree]),
        }
    }
}

pub fn triad_name(root: i32, triad: Triad) -> String {
    let suffix = match triad {
        Triad::Major => "",
        Triad::Minor => "m",
        Triad::Dim => "°",
        Triad::Aug => "+",
    };
    format!("{}{}", pitch_class_name(root), suffix)
}

/// The seven chords of a key, from the tonic up.
pub fn chords_in_key(key_root: i32, scale: Scale) -> [KeyChord; 7] {
    let steps = scale.steps();
    let key_root = key_root.rem_euclid(12);
    // The tonic sits between F#3 and F4, so the chords stay clear of the keyswitches.
    let tonic = if key_root <= 5 { 60 + key_root } else { 48 + key_root };

    std::array::from_fn(|degree| {
        let above = |count: usize| {
            let target = degree + count;
            steps[target % 7] + 12 * (target / 7) as i32 - steps[degree]
        };
        let triad = match (above(2), above(4)) {
            (4, 7) => Triad::Major,
            (3, 6) => Triad::Dim,
            (4, 8) => Triad::Aug,
            _ => Triad::Minor,
        };
        KeyChord {
            degree,
            root: (key_root + steps[degree]).rem_euclid(12),
            triad,
            note: (tonic + steps[degree]) as u8,
            extensions: 0,
            intervals: triad.intervals(),
        }
    })
}

/// True for the scales whose home chord is minor.
pub fn is_minor(scale: Scale) -> bool {
    chords_in_key(0, scale)[0].triad == Triad::Minor
}

// ------------------------------------------------------------ circle of fifths

/// The three rings of the circle, from the outside in.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Ring {
    Major,
    Minor,
    Dim,
}

/// The root (pitch class) of the chord at a place on the circle. Position 0 is
/// the top and positions run clockwise in fifths: C, G, D ... on the outer ring,
/// each with its relative minor inside it and the diminished chord that leads
/// to its neighbour inside that (B° sits under G).
pub fn circle_root(ring: Ring, position: usize) -> i32 {
    let major = (position as i32 * 7).rem_euclid(12);
    match ring {
        Ring::Major => major,
        Ring::Minor => (major + 9) % 12,
        Ring::Dim => (major + 4) % 12,
    }
}

/// Where a chord sits on the circle. Augmented chords have no place on it.
pub fn circle_place(root: i32, triad: Triad) -> Option<(Ring, usize)> {
    // Seven is its own inverse in mod-12 arithmetic, so this undoes `circle_root`.
    let position = |major_root: i32| (major_root.rem_euclid(12) * 7 % 12) as usize;
    match triad {
        Triad::Major => Some((Ring::Major, position(root))),
        Triad::Minor => Some((Ring::Minor, position(root - 9))),
        Triad::Dim => Some((Ring::Dim, position(root - 4))),
        Triad::Aug => None,
    }
}

// ---------------------------------------------------------------- progressions

pub struct Progression {
    /// Stable name used when saving.
    pub id: &'static str,
    pub name: &'static str,
    /// One of GENRES.
    pub genre: &'static str,
    /// Whether it belongs to minor keys or major ones.
    pub minor: bool,
    /// Scale degrees, 0 = the tonic. One bar each.
    pub degrees: &'static [u8],
    /// One character per bar: '7' adds the key's seventh, '9' its seventh and
    /// ninth; anything else, or none, leaves a triad.
    pub colours: &'static str,
}

/// The genres, in the order they are listed.
pub const GENRES: [&str; 6] = [CLASSIC, HIP_HOP, TRAP, HOUSE, RNB, LOFI];

const CLASSIC: &str = "Classic";
const HIP_HOP: &str = "Hip hop";
const TRAP: &str = "Trap";
const HOUSE: &str = "House";
const RNB: &str = "R&B";
const LOFI: &str = "Lo-fi";

const fn classic(id: &'static str, name: &'static str, minor: bool, degrees: &'static [u8]) -> Progression {
    Progression { id, name, genre: CLASSIC, minor, degrees, colours: "" }
}

const fn genre(genre: &'static str, id: &'static str, name: &'static str, minor: bool, degrees: &'static [u8], colours: &'static str) -> Progression {
    Progression { id, name, genre, minor, degrees, colours }
}

// Keep in step with progressions() in Source/KeyTools.cpp.
pub const PROGRESSIONS: &[Progression] = &[
    classic("pop", "Pop", false, &[0, 4, 5, 3]),
    classic("fifties", "Fifties", false, &[0, 5, 3, 4]),
    classic("rock", "Three chord", false, &[0, 3, 4, 3]),
    classic("ballad", "Ballad", false, &[5, 3, 0, 4]),
    classic("jazz", "Jazz", false, &[1, 4, 0, 0]),
    classic("turnaround", "Turnaround", false, &[0, 5, 1, 4]),
    classic("rising", "Rising", false, &[3, 4, 2, 5]),
    classic("canon", "Canon", false, &[0, 4, 5, 2, 3, 0, 3, 4]),
    classic("blues", "12-bar blues", false, &[0, 0, 0, 0, 3, 3, 0, 0, 4, 3, 0, 4]),
    classic("epic", "Epic", true, &[0, 5, 2, 6]),
    classic("descent", "Descent", true, &[0, 6, 5, 4]),
    classic("minor-three", "Three chord", true, &[0, 3, 4, 0]),
    classic("minor-jazz", "Jazz", true, &[1, 4, 0, 0]),
    classic("drive", "Drive", true, &[0, 6, 5, 6]),
    classic("lift", "Lift", true, &[0, 3, 6, 2]),
    classic("lament", "Lament", true, &[0, 5, 3, 4]),
    classic("minor-blues", "12-bar minor blues", true, &[0, 0, 0, 0, 3, 3, 0, 0, 5, 4, 0, 0]),
    //
    genre(HIP_HOP, "hiphop-soul", "Soul sample", false, &[3, 2, 1, 0], "7777"),
    genre(HIP_HOP, "hiphop-nod", "Head nod", false, &[0, 3], "77"),
    genre(HIP_HOP, "hiphop-boombap", "Boom bap", true, &[0, 3], "77"),
    genre(HIP_HOP, "hiphop-night", "Night ride", true, &[0, 5, 2, 4], "9777"),
    genre(HIP_HOP, "hiphop-dusty", "Dusty", true, &[5, 4, 0, 0], "7799"),
    //
    genre(TRAP, "trap-dark", "Dark", true, &[0, 5], ""),
    genre(TRAP, "trap-step", "Half step", true, &[0, 1], ""),
    genre(TRAP, "trap-sad", "Sad", true, &[5, 6, 0, 0], ""),
    genre(TRAP, "trap-menace", "Menace", true, &[0, 0, 5, 4], ""),
    genre(TRAP, "trap-cold", "Cold", true, &[0, 2, 5, 4], ""),
    //
    genre(HOUSE, "house-deep", "Deep", true, &[0, 3, 5, 4], "9977"),
    genre(HOUSE, "house-piano", "Piano", true, &[0, 2, 6, 3], ""),
    genre(HOUSE, "house-late", "Late night", true, &[3, 4, 0, 0], "7799"),
    genre(HOUSE, "house-anthem", "Anthem", false, &[3, 0, 4, 5], ""),
    genre(HOUSE, "house-disco", "Disco", false, &[1, 4, 0, 5], "7777"),
    //
    genre(RNB, "rnb-neo", "Neo soul", false, &[1, 4, 0, 3], "9797"),
    genre(RNB, "rnb-slow", "Slow jam", false, &[0, 2, 3, 4], "7777"),
    genre(RNB, "rnb-velvet", "Velvet", true, &[3, 6, 2, 5], "7777"),
    genre(RNB, "rnb-after", "After hours", true, &[0, 4, 3, 4], "9777"),
    //
    genre(LOFI, "lofi-study", "Study", false, &[0, 3, 2, 5], "7777"),
    genre(LOFI, "lofi-rain", "Rainy", false, &[1, 4, 2, 5], "7777"),
    genre(LOFI, "lofi-dusk", "Dusk", true, &[3, 0, 5, 4], "9977"),
];

pub fn progression_index(id: &str) -> Option<usize> {
    PROGRESSIONS.iter().position(|p| p.id == id)
}

impl Progression {
    /// The EXT_ bits one bar adds to its chord.
    pub fn extensions(&self, step: usize) -> u32 {
        match self.colours.as_bytes().get(step) {
            // With key lock on this is the key's own seventh.
            Some(b'7') => EXT_MIN7,
            Some(b'9') => EXT_MIN7 | EXT_9,
            _ => 0,
        }
    }

    /// The chords of the progression in a key, one per bar.
    pub fn chords(&self, key_root: i32, scale: Scale) -> Vec<KeyChord> {
        let in_key = chords_in_key(key_root, scale);
        self.degrees
            .iter()
            .enumerate()
            .map(|(step, &degree)| {
                let mut chord = in_key[degree as usize % 7];
                chord.extensions = self.extensions(step);
                if chord.extensions != 0 {
                    let spec = ChordSpec {
                        root: i32::from(chord.note),
                        key_lock: true,
                        key_root: key_root.rem_euclid(12),
                        scale,
                        extensions: chord.extensions,
                        ..ChordSpec::default()
                    };
                    chord.intervals = build_chord(&spec).interval_mask;
                }
                chord
            })
            .collect()
    }

    /// "Pop   I – V – vi – IV"; long progressions show their name alone.
    pub fn label(&self, scale: Scale) -> String {
        if self.degrees.len() > 4 {
            return self.name.to_string();
        }
        let numerals: Vec<String> = self.chords(0, scale).iter().map(KeyChord::numeral).collect();
        format!("{}   {}", self.name, numerals.join(" – "))
    }

    pub fn steps(&self, key_root: i32, scale: Scale) -> Steps {
        let mut steps = Steps::default();
        for chord in self.chords(key_root, scale).iter().take(MAX_STEPS) {
            steps.notes[steps.len as usize] = chord.note;
            steps.extensions[steps.len as usize] = chord.extensions as u8;
            steps.len += 1;
        }
        steps
    }

    /// "Pop in G major"
    pub fn clip_name(&self, key_root: i32, scale: Scale) -> String {
        format!("{} in {} {}", self.name, pitch_class_name(key_root), scale.label().to_lowercase())
    }

    /// The progression as block chords, one bar each, voiced the way the chord
    /// engine would voice them with these settings (the key comes from them too).
    pub fn clip(&self, settings: &ChordSpec) -> Vec<ClipNote> {
        let steps = self.steps(settings.key_root, settings.scale);
        let mut notes = Vec::new();
        for index in 0..steps.len() {
            let (note, extensions) = steps.get(index);
            let spec = ChordSpec {
                root: i32::from(note),
                // A progression is its key's own chords.
                key_lock: true,
                extensions: settings.extensions | extensions,
                ..*settings
            };
            for &note in build_chord(&spec).notes() {
                notes.push(ClipNote {
                    start: index as f64 * Player::BEATS_PER_STEP,
                    length: Player::BEATS_PER_STEP,
                    note: note.clamp(0, 127) as u8,
                    velocity: Player::VELOCITY,
                });
            }
        }
        notes
    }
}

/// One note of a clip. Times are in beats (quarter notes) from the clip's start.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct ClipNote {
    pub start: f64,
    pub length: f64,
    pub note: u8,
    pub velocity: u8,
}

/// A standard MIDI file (one track, 480 ticks to the beat) holding the notes.
pub fn midi_file(notes: &[ClipNote], track_name: &str) -> Vec<u8> {
    const TICKS_PER_BEAT: i64 = 480;
    const TICKS_PER_BAR: i64 = 4 * TICKS_PER_BEAT;

    // (tick, on, note, velocity): note-offs sort ahead of note-ons at the same tick.
    let mut events: Vec<(i64, u8, u8, u8)> = Vec::new();
    let mut end = 0;
    for n in notes {
        let on = ((n.start * TICKS_PER_BEAT as f64).round() as i64).max(0);
        let off = (((n.start + n.length) * TICKS_PER_BEAT as f64).round() as i64).max(on + 1);
        let note = n.note.min(127);
        events.push((on, 1, note, n.velocity.clamp(1, 127)));
        events.push((off, 0, note, 0));
        end = end.max(off);
    }
    events.sort_by_key(|&(tick, on, note, _)| (tick, on, note));

    fn variable_length(track: &mut Vec<u8>, mut value: i64) {
        let mut bytes = vec![(value & 0x7f) as u8];
        loop {
            value >>= 7;
            if value <= 0 {
                break;
            }
            bytes.push((value & 0x7f) as u8 | 0x80);
        }
        track.extend(bytes.iter().rev());
    }

    // Track name, then a 4/4 time signature.
    let name = &track_name.as_bytes()[..track_name.len().min(127)];
    let mut track = vec![0, 0xff, 0x03, name.len() as u8];
    track.extend_from_slice(name);
    track.extend_from_slice(&[0, 0xff, 0x58, 4, 4, 2, 24, 8]);

    let mut now = 0;
    for &(tick, on, note, velocity) in &events {
        variable_length(&mut track, tick - now);
        track.extend_from_slice(&[if on == 1 { 0x90 } else { 0x80 }, note, velocity]);
        now = tick;
    }

    // The track ends on a bar line, so the clip loops cleanly.
    end = (end + TICKS_PER_BAR - 1) / TICKS_PER_BAR * TICKS_PER_BAR;
    variable_length(&mut track, end - now);
    track.extend_from_slice(&[0xff, 0x2f, 0]);

    let mut file = b"MThd".to_vec();
    file.extend_from_slice(&[0, 0, 0, 6, 0, 0, 0, 1, (TICKS_PER_BEAT >> 8) as u8, (TICKS_PER_BEAT & 0xff) as u8]);
    file.extend_from_slice(b"MTrk");
    file.extend_from_slice(&(track.len() as u32).to_be_bytes());
    file.extend_from_slice(&track);
    file
}

pub const MAX_STEPS: usize = 16;

/// The keys a progression presses, in order, and what each bar adds to its chord.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Steps {
    notes: [u8; MAX_STEPS],
    extensions: [u8; MAX_STEPS],
    len: u8,
}

impl Steps {
    pub fn len(&self) -> usize {
        self.len as usize
    }

    /// The key for one bar, and the EXT_ bits to add to its chord.
    pub fn get(&self, index: usize) -> (u8, u32) {
        (self.notes[index], u32::from(self.extensions[index]))
    }

    #[cfg(test)]
    pub fn notes(&self) -> &[u8] {
        &self.notes[..self.len as usize]
    }
}

/// Plays a progression by pressing one key per bar, in time with the tempo.
#[derive(Default)]
pub struct Player {
    /// The key being held, and what its bar adds to the chord.
    held: Option<(u8, u32)>,
    step: usize,
    /// Samples into the current step.
    position: f64,
}

impl Player {
    pub const BEATS_PER_STEP: f64 = 4.0;
    const VELOCITY: u8 = 96;

    /// The step being played, if one is.
    pub fn step(&self) -> Option<usize> {
        self.held.map(|_| self.step)
    }

    /// Adds this block's key presses to `out`. `steps` is `None` when stopped.
    pub fn process(&mut self, steps: Option<&Steps>, out: &mut Vec<Timed<KeyEvent>>, num_samples: usize, sample_rate: f64, bpm: f64) {
        let steps = match steps {
            Some(steps) if steps.len() > 0 => steps,
            _ => {
                if let Some((note, _)) = self.held.take() {
                    out.push(Timed { time: 0, event: KeyEvent::Up { note } });
                    // Keys played by hand are plain again.
                    out.push(Timed { time: 0, event: KeyEvent::Colour { extensions: 0 } });
                }
                self.step = 0;
                self.position = 0.0;
                return;
            }
        };

        let step_length = (Self::BEATS_PER_STEP * 60.0 / bpm.max(1.0) * sample_rate).max(1.0);

        // Starting, or the key or progression changed under the step being played.
        if self.held.is_none() {
            self.step = 0;
            self.position = 0.0;
        }
        self.step %= steps.len();
        if self.held != Some(steps.get(self.step)) {
            self.press(steps.get(self.step), 0, out);
        }

        let mut time = 0.0;
        loop {
            let to_next = step_length - self.position;
            if time + to_next >= num_samples as f64 {
                self.position += num_samples as f64 - time;
                break;
            }
            time += to_next;
            self.position = 0.0;
            self.step = (self.step + 1) % steps.len();
            // Every bar is struck afresh, also when the chord repeats.
            self.press(steps.get(self.step), time as usize, out);
        }
    }

    fn press(&mut self, step: (u8, u32), time: usize, out: &mut Vec<Timed<KeyEvent>>) {
        if let Some((previous, _)) = self.held.replace(step) {
            out.push(Timed { time, event: KeyEvent::Up { note: previous } });
        }
        out.push(Timed { time, event: KeyEvent::Colour { extensions: step.1 } });
        out.push(Timed { time, event: KeyEvent::Down { note: step.0, velocity: Self::VELOCITY } });
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn names(key_root: i32, scale: Scale) -> Vec<String> {
        chords_in_key(key_root, scale).iter().map(KeyChord::name).collect()
    }

    fn numerals(scale: Scale) -> Vec<String> {
        chords_in_key(0, scale).iter().map(KeyChord::numeral).collect()
    }

    #[test]
    fn chords_that_fit_a_key() {
        assert_eq!(names(0, Scale::Major), ["C", "Dm", "Em", "F", "G", "Am", "B°"]);
        assert_eq!(numerals(Scale::Major), ["I", "ii", "iii", "IV", "V", "vi", "vii°"]);
        assert_eq!(names(9, Scale::Minor), ["Am", "B°", "C", "Dm", "Em", "F", "G"]);
        assert_eq!(numerals(Scale::Minor), ["i", "ii°", "III", "iv", "v", "VI", "VII"]);
        assert_eq!(names(9, Scale::HarmonicMinor), ["Am", "B°", "C+", "Dm", "E", "F", "Ab°"]);
        assert_eq!(names(2, Scale::Dorian), ["Dm", "Em", "F", "G", "Am", "B°", "C"]);
        assert_eq!(names(7, Scale::Major), ["G", "Am", "Bm", "C", "D", "Em", "F#°"]);
        assert!(!is_minor(Scale::Major) && !is_minor(Scale::Mixolydian) && !is_minor(Scale::Lydian));
        assert!(is_minor(Scale::Minor) && is_minor(Scale::Dorian) && is_minor(Scale::Phrygian) && is_minor(Scale::HarmonicMinor));
    }

    #[test]
    fn chord_keys_avoid_the_keyswitches() {
        for scale in Scale::ALL {
            for key_root in 0..12 {
                let chords = chords_in_key(key_root, scale);
                assert!(chords.iter().all(|c| (54..=76).contains(&c.note)), "{key_root} {scale:?}");
                assert!(chords.iter().all(|c| i32::from(c.note) % 12 == c.root));
                assert!(chords.windows(2).all(|pair| pair[0].note < pair[1].note));
            }
        }
    }

    #[test]
    fn the_circle() {
        let ring = |ring: Ring| -> Vec<String> {
            let triad = match ring {
                Ring::Major => Triad::Major,
                Ring::Minor => Triad::Minor,
                Ring::Dim => Triad::Dim,
            };
            (0..12).map(|i| triad_name(circle_root(ring, i), triad)).collect()
        };
        assert_eq!(ring(Ring::Major), ["C", "G", "D", "A", "E", "B", "F#", "C#", "Ab", "Eb", "Bb", "F"]);
        assert_eq!(ring(Ring::Minor), ["Am", "Em", "Bm", "F#m", "C#m", "Abm", "Ebm", "Bbm", "Fm", "Cm", "Gm", "Dm"]);
        assert_eq!(ring(Ring::Dim)[1], "B°");

        // Every place maps back to itself.
        for (ring, triad) in [(Ring::Major, Triad::Major), (Ring::Minor, Triad::Minor), (Ring::Dim, Triad::Dim)] {
            for position in 0..12 {
                assert_eq!(circle_place(circle_root(ring, position), triad), Some((ring, position)));
            }
        }
        assert_eq!(circle_place(0, Triad::Aug), None);

        // The chords of a major key sit together: three majors, their three minors, one diminished.
        let places: Vec<_> = chords_in_key(0, Scale::Major).iter().filter_map(|c| circle_place(c.root, c.triad)).collect();
        assert_eq!(
            places,
            [(Ring::Major, 0), (Ring::Minor, 11), (Ring::Minor, 1), (Ring::Major, 11), (Ring::Major, 1), (Ring::Minor, 0), (Ring::Dim, 1)]
        );
    }

    #[test]
    fn triads_from_intervals() {
        assert_eq!(Triad::from_intervals(0b1001_0001), Some(Triad::Major));
        assert_eq!(Triad::from_intervals(0b1000_1001 | 1 << 10 | 1 << 14), Some(Triad::Minor));
        assert_eq!(Triad::from_intervals(0b0100_1001), Some(Triad::Dim));
        assert_eq!(Triad::from_intervals(0b1010_0001), None, "a sus chord has no place on the circle");
    }

    #[test]
    fn progressions_are_well_formed() {
        let mut ids: Vec<&str> = PROGRESSIONS.iter().map(|p| p.id).collect();
        ids.sort_unstable();
        ids.dedup();
        assert_eq!(ids.len(), PROGRESSIONS.len(), "ids are unique");

        for (index, progression) in PROGRESSIONS.iter().enumerate() {
            assert!(!progression.degrees.is_empty() && progression.degrees.len() <= MAX_STEPS);
            assert!(progression.degrees.iter().all(|&d| d < 7));
            assert_eq!(progression_index(progression.id), Some(index));
        }

        let pop = &PROGRESSIONS[progression_index("pop").unwrap()];
        let chords: Vec<String> = pop.chords(0, Scale::Major).iter().map(KeyChord::name).collect();
        assert_eq!(chords, ["C", "G", "Am", "F"]);
        assert_eq!(pop.label(Scale::Major), "Pop   I – V – vi – IV");
        assert_eq!(pop.steps(0, Scale::Major).notes(), [60, 67, 69, 65]);
        assert!(pop.chords(0, Scale::Major).iter().all(|chord| chord.extensions == 0));

        let epic = &PROGRESSIONS[progression_index("epic").unwrap()];
        let chords: Vec<String> = epic.chords(9, Scale::Minor).iter().map(KeyChord::name).collect();
        assert_eq!(chords, ["Am", "F", "C", "G"]);
        assert_eq!(PROGRESSIONS[progression_index("blues").unwrap()].label(Scale::Major), "12-bar blues");
    }

    #[test]
    fn player_presses_one_key_per_bar() {
        let steps = PROGRESSIONS[0].steps(0, Scale::Major);
        let mut player = Player::default();
        let mut log: Vec<(usize, KeyEvent)> = Vec::new();
        let (sample_rate, bpm, block) = (48_000.0, 120.0, 480);
        let bar = 96_000;

        // Nine bars: the four-bar progression twice round, and one more.
        let mut out = Vec::new();
        for index in 0..(9 * bar / block) {
            out.clear();
            player.process(Some(&steps), &mut out, block, sample_rate, bpm);
            assert!(out.windows(2).all(|pair| pair[0].time <= pair[1].time));
            log.extend(out.iter().map(|t| (index * block + t.time, t.event)));
        }

        let downs: Vec<(usize, u8)> = log
            .iter()
            .filter_map(|&(time, event)| match event {
                KeyEvent::Down { note, .. } => Some((time, note)),
                _ => None,
            })
            .collect();
        let expected: Vec<(usize, u8)> = [60, 67, 69, 65, 60, 67, 69, 65, 60].iter().enumerate().map(|(i, &n)| (i * bar, n)).collect();
        assert_eq!(downs, expected);
        assert_eq!(player.step(), Some(0));

        // Each key is let go at the moment the next is pressed.
        let ups = log.iter().filter(|(_, event)| matches!(event, KeyEvent::Up { .. })).count();
        assert_eq!(ups, downs.len() - 1);

        // Changing key mid-bar moves the held chord at once and keeps the place in the bar.
        // (Half a bar further on, the player is in the second bar, on G.)
        for _ in 0..100 {
            out.clear();
            player.process(Some(&steps), &mut out, block, sample_rate, bpm);
        }
        assert_eq!(player.step(), Some(1));
        let in_g = PROGRESSIONS[0].steps(7, Scale::Major);
        out.clear();
        player.process(Some(&in_g), &mut out, block, sample_rate, bpm);
        assert_eq!(out.len(), 3);
        assert!(matches!(out[0].event, KeyEvent::Up { note: 67 }) && matches!(out[2].event, KeyEvent::Down { note: 62, .. }));
        assert_eq!(player.step(), Some(1));

        // Stopping lets go.
        out.clear();
        player.process(None, &mut out, block, sample_rate, bpm);
        assert!(matches!(out[..], [Timed { time: 0, event: KeyEvent::Up { note: 62 } }, Timed { time: 0, event: KeyEvent::Colour { extensions: 0 } }]));
        assert_eq!(player.step(), None);
        out.clear();
        player.process(None, &mut out, block, sample_rate, bpm);
        assert!(out.is_empty());
    }

    #[test]
    fn repeated_chords_are_struck_again() {
        let blues = PROGRESSIONS[progression_index("blues").unwrap()].steps(0, Scale::Major);
        let mut player = Player::default();
        let mut out = Vec::new();
        // One block that spans two and a half bars at a very fast tempo.
        player.process(Some(&blues), &mut out, 1000, 1000.0, 600.0);
        let events: Vec<(usize, bool)> = out
            .iter()
            .filter(|t| !matches!(t.event, KeyEvent::Colour { .. }))
            .map(|t| (t.time, matches!(t.event, KeyEvent::Down { .. })))
            .collect();
        assert_eq!(events, [(0, true), (400, false), (400, true), (800, false), (800, true)]);
    }

    fn by_id(id: &str) -> &'static Progression {
        &PROGRESSIONS[progression_index(id).unwrap()]
    }

    fn chord_names(id: &str, key_root: i32, scale: Scale) -> Vec<String> {
        by_id(id).chords(key_root, scale).iter().map(KeyChord::name).collect()
    }

    #[test]
    fn genres_and_richer_chords() {
        assert_eq!(GENRES, ["Classic", "Hip hop", "Trap", "House", "R&B", "Lo-fi"]);
        assert_eq!(PROGRESSIONS.len(), 39);
        assert!(PROGRESSIONS.iter().all(|p| GENRES.contains(&p.genre)));
        assert!(PROGRESSIONS.iter().all(|p| p.colours.is_empty() || p.colours.len() == p.degrees.len()));
        let count = |genre: &str, minor: bool| PROGRESSIONS.iter().filter(|p| p.genre == genre && p.minor == minor).count();
        assert_eq!((count("Classic", false), count("Classic", true)), (9, 8));
        assert_eq!(count("Hip hop", false) + count("Hip hop", true), 5);
        assert_eq!((count("Trap", false), count("Trap", true)), (0, 5));
        assert_eq!(count("House", false) + count("House", true), 5);

        assert_eq!(chord_names("hiphop-soul", 0, Scale::Major), ["Fmaj7", "Em7", "Dm7", "Cmaj7"]);
        assert_eq!(chord_names("house-deep", 9, Scale::Minor), ["Am9", "Dm9", "Fmaj7", "Em7"]);
        assert_eq!(chord_names("rnb-neo", 0, Scale::Major), ["Dm9", "G7", "Cmaj9", "Fmaj7"]);
        assert_eq!(chord_names("rnb-velvet", 9, Scale::Minor), ["Dm7", "G7", "Cmaj7", "Fmaj7"]);
        assert_eq!(chord_names("trap-step", 4, Scale::Phrygian), ["Em", "F"]);
        assert_eq!(chord_names("trap-sad", 9, Scale::Minor), ["F", "G", "Am", "Am"]);
        assert_eq!(by_id("hiphop-boombap").label(Scale::Minor), "Boom bap   i – iv");

        let neo = by_id("rnb-neo").steps(0, Scale::Major);
        assert_eq!(neo.notes(), [62, 67, 60, 65]);
        assert_eq!((0..4).map(|i| neo.get(i).1).collect::<Vec<_>>(), [EXT_MIN7 | EXT_9, EXT_MIN7, EXT_MIN7 | EXT_9, EXT_MIN7]);
        assert_eq!(by_id("pop").steps(0, Scale::Major).get(0), (60, 0));
    }

    #[test]
    fn key_presses_carry_their_colour() {
        let steps = by_id("rnb-neo").steps(0, Scale::Major);
        let mut player = Player::default();
        let mut out = Vec::new();
        player.process(Some(&steps), &mut out, 1000, 1000.0, 600.0);
        let events: Vec<KeyEvent> = out.iter().map(|t| t.event).collect();
        assert_eq!(
            events[..5],
            [
                KeyEvent::Colour { extensions: EXT_MIN7 | EXT_9 },
                KeyEvent::Down { note: 62, velocity: 96 },
                KeyEvent::Up { note: 62 },
                KeyEvent::Colour { extensions: EXT_MIN7 },
                KeyEvent::Down { note: 67, velocity: 96 },
            ]
        );
    }

    #[test]
    fn the_clip_of_a_progression() {
        let pitch_classes = |notes: &[ClipNote], start: f64| -> Vec<u8> {
            let mut classes: Vec<u8> = notes.iter().filter(|n| n.start == start).map(|n| n.note % 12).collect();
            classes.sort_unstable();
            classes.dedup();
            classes
        };

        // C major, voice-led, close, with a bass note.
        let pop = by_id("pop").clip(&ChordSpec::default());
        assert_eq!(pop.len(), 16, "four chords of three notes and a bass note");
        assert_eq!(pitch_classes(&pop, 0.0), [0, 4, 7]);
        assert_eq!(pitch_classes(&pop, 4.0), [2, 7, 11]);
        assert_eq!(pitch_classes(&pop, 8.0), [0, 4, 9]);
        assert_eq!(pitch_classes(&pop, 12.0), [0, 5, 9]);
        assert!(pop.iter().all(|n| n.length == 4.0 && n.velocity == 96));
        assert_eq!(pop.iter().filter(|n| n.start == 4.0).map(|n| n.note).collect::<Vec<_>>(), [43, 55, 59, 62]);

        let settings = ChordSpec { key_root: 9, scale: Scale::Minor, bass: false, spread: crate::chord::Spread::Open, ..ChordSpec::default() };
        let deep = by_id("house-deep").clip(&settings);
        assert_eq!(deep.len(), 5 + 5 + 4 + 4, "two ninths and two sevenths");
        assert_eq!(pitch_classes(&deep, 0.0), [0, 4, 7, 9, 11]);
        assert_eq!(pitch_classes(&deep, 8.0), [0, 4, 5, 9]);

        assert_eq!(by_id("pop").clip_name(7, Scale::Major), "Pop in G major");
        assert_eq!(by_id("trap-step").clip_name(4, Scale::Phrygian), "Half step in E phrygian");
        assert_eq!(by_id("lament").clip_name(9, Scale::HarmonicMinor), "Lament in A harmonic minor");
    }

    #[test]
    fn the_midi_file() {
        let bytes = midi_file(&by_id("pop").clip(&ChordSpec::default()), "Pop in C major");
        assert_eq!(&bytes[..14], [b'M', b'T', b'h', b'd', 0, 0, 0, 6, 0, 0, 0, 1, 0x01, 0xe0]);
        assert_eq!(&bytes[14..18], b"MTrk");
        assert_eq!(u32::from_be_bytes([bytes[18], bytes[19], bytes[20], bytes[21]]) as usize, bytes.len() - 22);
        assert_eq!(&bytes[bytes.len() - 3..], [0xff, 0x2f, 0]);

        // The same bytes as the plugin writes (tests/PosyTests.cpp has the same numbers).
        let hash = bytes.iter().fold(2_166_136_261u32, |hash, &b| (hash ^ u32::from(b)).wrapping_mul(16_777_619));
        assert_eq!((bytes.len(), hash), (184, 4_154_231_313));
    }
}
