//! The key section: the chords that fit a key, where they sit on the circle of
//! fifths, a set of common progressions, and the player that steps through one.

use crate::chord::{pitch_class_name, Scale};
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
}

impl KeyChord {
    /// C, Dm, B°, Eb+
    pub fn name(&self) -> String {
        triad_name(self.root, self.triad)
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
        KeyChord { degree, root: (key_root + steps[degree]).rem_euclid(12), triad, note: (tonic + steps[degree]) as u8 }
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
    /// Whether it belongs to minor keys or major ones.
    pub minor: bool,
    /// Scale degrees, 0 = the tonic. One bar each.
    pub degrees: &'static [u8],
}

pub const PROGRESSIONS: &[Progression] = &[
    Progression { id: "pop", name: "Pop", minor: false, degrees: &[0, 4, 5, 3] },
    Progression { id: "fifties", name: "Fifties", minor: false, degrees: &[0, 5, 3, 4] },
    Progression { id: "rock", name: "Three chord", minor: false, degrees: &[0, 3, 4, 3] },
    Progression { id: "ballad", name: "Ballad", minor: false, degrees: &[5, 3, 0, 4] },
    Progression { id: "jazz", name: "Jazz", minor: false, degrees: &[1, 4, 0, 0] },
    Progression { id: "turnaround", name: "Turnaround", minor: false, degrees: &[0, 5, 1, 4] },
    Progression { id: "rising", name: "Rising", minor: false, degrees: &[3, 4, 2, 5] },
    Progression { id: "canon", name: "Canon", minor: false, degrees: &[0, 4, 5, 2, 3, 0, 3, 4] },
    Progression { id: "blues", name: "12-bar blues", minor: false, degrees: &[0, 0, 0, 0, 3, 3, 0, 0, 4, 3, 0, 4] },
    Progression { id: "epic", name: "Epic", minor: true, degrees: &[0, 5, 2, 6] },
    Progression { id: "descent", name: "Descent", minor: true, degrees: &[0, 6, 5, 4] },
    Progression { id: "minor-three", name: "Three chord", minor: true, degrees: &[0, 3, 4, 0] },
    Progression { id: "minor-jazz", name: "Jazz", minor: true, degrees: &[1, 4, 0, 0] },
    Progression { id: "drive", name: "Drive", minor: true, degrees: &[0, 6, 5, 6] },
    Progression { id: "lift", name: "Lift", minor: true, degrees: &[0, 3, 6, 2] },
    Progression { id: "lament", name: "Lament", minor: true, degrees: &[0, 5, 3, 4] },
    Progression { id: "minor-blues", name: "12-bar minor blues", minor: true, degrees: &[0, 0, 0, 0, 3, 3, 0, 0, 5, 4, 0, 0] },
];

pub fn progression_index(id: &str) -> Option<usize> {
    PROGRESSIONS.iter().position(|p| p.id == id)
}

impl Progression {
    /// The chords of the progression in a key, one per bar.
    pub fn chords(&self, key_root: i32, scale: Scale) -> Vec<KeyChord> {
        let in_key = chords_in_key(key_root, scale);
        self.degrees.iter().map(|&degree| in_key[degree as usize % 7]).collect()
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
            steps.len += 1;
        }
        steps
    }
}

pub const MAX_STEPS: usize = 16;

/// The keys a progression presses, in order.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Steps {
    notes: [u8; MAX_STEPS],
    len: u8,
}

impl Steps {
    pub fn notes(&self) -> &[u8] {
        &self.notes[..self.len as usize]
    }
}

/// Plays a progression by pressing one key per bar, in time with the tempo.
#[derive(Default)]
pub struct Player {
    held: Option<u8>,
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
        let notes = steps.map(Steps::notes).unwrap_or_default();

        if notes.is_empty() {
            if let Some(note) = self.held.take() {
                out.push(Timed { time: 0, event: KeyEvent::Up { note } });
            }
            self.step = 0;
            self.position = 0.0;
            return;
        }

        let step_length = (Self::BEATS_PER_STEP * 60.0 / bpm.max(1.0) * sample_rate).max(1.0);

        // Starting, or the key or progression changed under the step being played.
        if self.held.is_none() {
            self.step = 0;
            self.position = 0.0;
        }
        self.step %= notes.len();
        if self.held != Some(notes[self.step]) {
            self.press(notes[self.step], 0, out);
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
            self.step = (self.step + 1) % notes.len();
            // Every bar is struck afresh, also when the chord repeats.
            self.press(notes[self.step], time as usize, out);
        }
    }

    fn press(&mut self, note: u8, time: usize, out: &mut Vec<Timed<KeyEvent>>) {
        if let Some(previous) = self.held.replace(note) {
            out.push(Timed { time, event: KeyEvent::Up { note: previous } });
        }
        out.push(Timed { time, event: KeyEvent::Down { note, velocity: Self::VELOCITY } });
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
        assert_eq!(out.len(), 2);
        assert!(matches!(out[0].event, KeyEvent::Up { note: 67 }) && matches!(out[1].event, KeyEvent::Down { note: 62, .. }));
        assert_eq!(player.step(), Some(1));

        // Stopping lets go.
        out.clear();
        player.process(None, &mut out, block, sample_rate, bpm);
        assert!(matches!(out[..], [Timed { time: 0, event: KeyEvent::Up { note: 62 } }]));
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
        let events: Vec<(usize, bool)> = out.iter().map(|t| (t.time, matches!(t.event, KeyEvent::Down { .. }))).collect();
        assert_eq!(events, [(0, true), (400, false), (400, true), (800, false), (800, true)]);
    }
}
