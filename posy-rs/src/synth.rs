//! Posy's built-in sound: a small two-oscillator polysynth with a filter per voice.
//! Oscillator 2 can also frequency-modulate oscillator 1, which is where the
//! electric-piano and bell sounds come from.

use std::f32::consts::{PI, TAU};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Wave {
    Sine,
    Triangle,
    Saw,
    Square,
}

#[derive(Clone, Copy, Debug)]
pub struct Sound {
    pub name: &'static str,
    wave1: Wave,
    wave2: Wave,
    /// Oscillator 2 pitch offset.
    semitones2: f32,
    /// Oscillator 2 detune.
    detune_cents: f32,
    /// Oscillator 2 level, 0..1.
    mix2: f32,
    /// Filter cutoff at middle C.
    cutoff_hz: f32,
    /// How far the cutoff follows the key, 0..1.
    key_track: f32,
    /// Filter envelope depth.
    env_octaves: f32,
    resonance: f32,
    /// Attack, decay, sustain, release.
    amp: [f32; 4],
    /// Also shapes the FM amount and the noise.
    filt: [f32; 4],
    /// How far velocity opens the filter.
    velocity_octaves: f32,
    gain: f32,
    /// How hard oscillator 2 modulates oscillator 1's phase (radians).
    fm: f32,
    /// Level of a sine one octave below oscillator 1.
    sub: f32,
    /// Pulse-width movement on square waves, 0..0.45.
    pwm: f32,
    /// Vibrato depth; fades in after the note starts.
    vibrato_cents: f32,
    vibrato_hz: f32,
    /// Level of noise mixed in before the filter.
    noise: f32,
}

macro_rules! sound {
    ($name:expr, $w1:ident, $w2:ident, $semi:expr, $det:expr, $mix:expr, $cut:expr, $key:expr, $env:expr, $res:expr,
     $amp:expr, $filt:expr, $vel:expr, $gain:expr, $fm:expr, $sub:expr, $pwm:expr, $vc:expr, $vh:expr, $noise:expr) => {
        Sound {
            name: $name,
            wave1: Wave::$w1,
            wave2: Wave::$w2,
            semitones2: $semi,
            detune_cents: $det,
            mix2: $mix,
            cutoff_hz: $cut,
            key_track: $key,
            env_octaves: $env,
            resonance: $res,
            amp: $amp,
            filt: $filt,
            velocity_octaves: $vel,
            gain: $gain,
            fm: $fm,
            sub: $sub,
            pwm: $pwm,
            vibrato_cents: $vc,
            vibrato_hz: $vh,
            noise: $noise,
        }
    };
}

#[rustfmt::skip]
pub const SOUNDS: [Sound; 17] = [
    //      name          osc1      osc2      semi   det   mix   cutoff  key  env  res   amp A/D/S/R                filter A/D/S/R             vel  gain  fm   sub  pwm   vib c/Hz   noise
    sound!("Felt Keys",  Triangle, Sine,     12.0,  3.0, 0.25, 1400.0, 0.5, 2.2, 0.10, [0.003, 1.6, 0.20, 0.45], [0.001, 0.50, 0.10, 0.45], 1.6, 0.24, 0.0, 0.0, 0.00,  0.0, 0.0, 0.000),
    sound!("Warm Pad",   Saw,      Saw,       0.0, 14.0, 0.90,  750.0, 0.3, 1.4, 0.15, [0.350, 1.2, 0.85, 1.40], [0.600, 1.50, 0.60, 1.40], 0.8, 0.15, 0.0, 0.0, 0.00,  0.0, 0.0, 0.000),
    sound!("Glass",      Sine,     Sine,     24.0,  5.0, 0.35, 5000.0, 0.2, 0.5, 0.05, [0.002, 2.4, 0.00, 1.30], [0.001, 1.00, 0.00, 1.30], 1.0, 0.20, 0.0, 0.0, 0.00,  0.0, 0.0, 0.000),
    sound!("Soft Saw",   Saw,      Saw,       0.0,  8.0, 0.80, 2200.0, 0.4, 1.0, 0.10, [0.012, 0.6, 0.75, 0.35], [0.010, 0.60, 0.50, 0.35], 1.2, 0.16, 0.0, 0.0, 0.00,  0.0, 0.0, 0.000),
    sound!("Reed Organ", Square,   Sine,     12.0,  2.0, 0.50, 2600.0, 0.3, 0.0, 0.05, [0.006, 0.1, 1.00, 0.09], [0.001, 0.10, 1.00, 0.09], 0.3, 0.12, 0.0, 0.0, 0.00,  0.0, 0.0, 0.000),
    sound!("Pluck",      Saw,      Square,    0.0,  6.0, 0.50,  420.0, 0.5, 4.2, 0.25, [0.001, 0.7, 0.00, 0.30], [0.001, 0.16, 0.00, 0.30], 1.8, 0.17, 0.0, 0.0, 0.00,  0.0, 0.0, 0.000),
    sound!("Strings",    Saw,      Saw,      12.0, 18.0, 0.45, 3200.0, 0.3, 0.6, 0.05, [0.140, 0.8, 0.90, 0.65], [0.200, 1.00, 0.80, 0.65], 0.9, 0.16, 0.0, 0.0, 0.00,  5.0, 5.3, 0.000),
    sound!("Tine Piano", Sine,     Sine,      0.0,  0.0, 0.00, 7000.0, 0.3, 0.0, 0.00, [0.002, 2.8, 0.00, 0.35], [0.001, 0.90, 0.10, 0.35], 0.5, 0.24, 1.7, 0.0, 0.00,  0.0, 0.0, 0.000),
    sound!("FM Bells",   Sine,     Sine,     21.7,  0.0, 0.00, 9000.0, 0.2, 0.0, 0.00, [0.002, 3.5, 0.00, 1.60], [0.001, 2.20, 0.10, 1.60], 0.5, 0.19, 2.2, 0.0, 0.00,  0.0, 0.0, 0.000),
    sound!("Music Box",  Sine,     Sine,     24.0,  0.0, 0.10, 9000.0, 0.2, 0.0, 0.00, [0.001, 1.1, 0.00, 0.50], [0.001, 0.25, 0.05, 0.50], 0.5, 0.23, 1.1, 0.0, 0.00,  0.0, 0.0, 0.000),
    sound!("Lo-Fi Keys", Triangle, Sine,      0.0, 10.0, 0.60,  950.0, 0.4, 1.2, 0.20, [0.004, 1.3, 0.15, 0.40], [0.001, 0.40, 0.10, 0.40], 1.2, 0.19, 0.0, 0.0, 0.00, 14.0, 0.9, 0.015),
    sound!("PWM Pad",    Square,   Saw,       0.0,  9.0, 0.45, 1300.0, 0.3, 1.0, 0.12, [0.280, 1.2, 0.85, 1.10], [0.500, 1.60, 0.60, 1.10], 0.8, 0.14, 0.0, 0.0, 0.32,  4.0, 5.0, 0.000),
    sound!("Hollow Pad", Square,   Triangle, 12.0,  5.0, 0.60, 1000.0, 0.4, 0.8, 0.10, [0.400, 1.0, 0.90, 1.50], [0.700, 1.50, 0.70, 1.50], 0.6, 0.12, 0.0, 0.3, 0.00,  0.0, 0.0, 0.000),
    sound!("Brass",      Saw,      Saw,       0.0,  7.0, 0.70,  500.0, 0.4, 2.6, 0.15, [0.040, 0.3, 0.85, 0.22], [0.070, 0.45, 0.55, 0.25], 1.6, 0.17, 0.0, 0.0, 0.00,  6.0, 5.2, 0.000),
    sound!("Breath",     Sine,     Triangle, 12.0,  2.0, 0.18, 2400.0, 0.5, 0.4, 0.05, [0.070, 0.3, 0.90, 0.25], [0.050, 0.40, 0.60, 0.25], 0.8, 0.20, 0.0, 0.0, 0.00,  9.0, 4.8, 0.120),
    sound!("Poly Stab",  Saw,      Square,   12.0,  8.0, 0.50,  700.0, 0.4, 3.2, 0.30, [0.002, 0.35, 0.30, 0.20], [0.001, 0.22, 0.15, 0.20], 1.5, 0.19, 0.0, 0.0, 0.00,  0.0, 0.0, 0.000),
    sound!("Drawbars",   Sine,     Sine,     19.02, 0.0, 0.40, 6000.0, 0.2, 0.0, 0.00, [0.005, 0.1, 1.00, 0.08], [0.001, 0.10, 1.00, 0.08], 0.2, 0.13, 0.0, 0.6, 0.00,  3.0, 6.2, 0.000),
];

/// Index of a sound by name, for loading presets.
pub fn sound_index(name: &str) -> Option<usize> {
    SOUNDS.iter().position(|s| s.name.eq_ignore_ascii_case(name))
}

/// Settings shared by every voice.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct SynthSettings {
    pub sound: usize,
    /// -1..1, three octaves of cutoff either way.
    pub tone: f32,
    /// -1..1, quarter to four times the sound's own attack.
    pub attack_trim: f32,
    /// -1..1, quarter to four times the sound's own release.
    pub release_trim: f32,
}

#[derive(Clone, Copy, PartialEq)]
enum Stage {
    Idle,
    Attack,
    Decay,
    Sustain,
    Release,
}

/// Linear attack, decay, sustain, release envelope.
#[derive(Clone, Copy)]
struct Envelope {
    stage: Stage,
    value: f32,
    release_from: f32,
}

impl Envelope {
    const fn new() -> Self {
        Self { stage: Stage::Idle, value: 0.0, release_from: 0.0 }
    }

    fn note_on(&mut self) {
        self.stage = Stage::Attack;
    }

    fn note_off(&mut self) {
        if self.stage != Stage::Idle {
            self.release_from = self.value;
            self.stage = Stage::Release;
        }
    }

    fn is_active(&self) -> bool {
        self.stage != Stage::Idle
    }

    /// `adsr` is in seconds (and a 0..1 sustain level); `dt` is one sample in seconds.
    fn next(&mut self, adsr: &[f32; 4], dt: f32) -> f32 {
        let [attack, decay, sustain, release] = *adsr;

        match self.stage {
            Stage::Idle => {}
            Stage::Attack => {
                self.value += if attack > 0.0 { dt / attack } else { 1.0 };
                if self.value >= 1.0 {
                    self.value = 1.0;
                    self.stage = Stage::Decay;
                }
            }
            Stage::Decay => {
                self.value -= if decay > 0.0 { (1.0 - sustain) * dt / decay } else { 1.0 };
                if self.value <= sustain {
                    self.value = sustain;
                    self.stage = Stage::Sustain;
                }
            }
            Stage::Sustain => self.value = sustain,
            Stage::Release => {
                self.value -= if release > 0.0 { self.release_from.max(1.0e-4) * dt / release } else { 1.0 };
                if self.value <= 0.0 {
                    self.value = 0.0;
                    self.stage = Stage::Idle;
                }
            }
        }

        self.value
    }
}

fn poly_blep(mut t: f32, dt: f32) -> f32 {
    if t < dt {
        t /= dt;
        t + t - t * t - 1.0
    } else if t > 1.0 - dt {
        t = (t - 1.0) / dt;
        t * t + t + t + 1.0
    } else {
        0.0
    }
}

fn oscillator(wave: Wave, phase: f32, inc: f32, width: f32) -> f32 {
    match wave {
        Wave::Sine => (TAU * phase).sin(),
        Wave::Triangle => 4.0 * (phase - 0.5).abs() - 1.0,
        Wave::Saw => 2.0 * phase - 1.0 - poly_blep(phase, inc),
        Wave::Square => {
            // A pulse wave; width 0.5 is a square. The offset keeps it centred on zero.
            let mut falling = phase + 1.0 - width;
            if falling >= 1.0 {
                falling -= 1.0;
            }
            (if phase < width { 1.0 } else { -1.0 }) + poly_blep(phase, inc) - poly_blep(falling, inc)
                - (2.0 * width - 1.0)
        }
    }
}

/// Two-pole lowpass (trapezoidal state-variable filter).
#[derive(Clone, Copy, Default)]
struct Lowpass {
    ic1: f32,
    ic2: f32,
}

impl Lowpass {
    fn process(&mut self, input: f32, a: &[f32; 3]) -> f32 {
        let v3 = input - self.ic2;
        let v1 = a[0] * self.ic1 + a[1] * v3;
        let v2 = self.ic2 + a[1] * self.ic1 + a[2] * v3;
        self.ic1 = 2.0 * v1 - self.ic1;
        self.ic2 = 2.0 * v2 - self.ic2;
        v2
    }
}

struct Random(u32);

impl Random {
    fn next_u32(&mut self) -> u32 {
        self.0 = self.0.wrapping_mul(1_664_525).wrapping_add(1_013_904_223);
        self.0
    }

    /// 0..1
    fn next_f32(&mut self) -> f32 {
        (self.next_u32() >> 8) as f32 / 16_777_216.0
    }
}

struct Voice {
    sound: Sound,
    note: u8,
    /// Order the voice was started in, for stealing the oldest.
    started: u64,
    /// The key is up (or the voice was told to stop).
    released: bool,
    /// The key is up but the sustain pedal is holding the note.
    pedalled: bool,

    amp_env: Envelope,
    filter_env: Envelope,
    level: f32,
    velocity_cutoff: f32,
    phase1: f32,
    phase2: f32,
    phase_sub: f32,
    inc1: f32,
    inc2: f32,
    vibrato_phase: f32,
    vibrato_fade: f32,
    pwm_phase: f32,
    pulse_width: f32,
    lean: f32,
    filter_level: f32,
    coeffs: [f32; 3],
    amp_adsr: [f32; 4],
    filter_adsr: [f32; 4],
    left: Lowpass,
    right: Lowpass,
    noise: Random,
    control_counter: u32,
}

const CONTROL_INTERVAL: u32 = 16;

impl Voice {
    fn new(seed: u32) -> Self {
        Self {
            sound: SOUNDS[0],
            note: 60,
            started: 0,
            released: true,
            pedalled: false,
            amp_env: Envelope::new(),
            filter_env: Envelope::new(),
            level: 1.0,
            velocity_cutoff: 0.0,
            phase1: 0.0,
            phase2: 0.0,
            phase_sub: 0.0,
            inc1: 0.0,
            inc2: 0.0,
            vibrato_phase: 0.0,
            vibrato_fade: 0.0,
            pwm_phase: 0.0,
            pulse_width: 0.5,
            lean: 0.22,
            filter_level: 0.0,
            coeffs: [0.0; 3],
            amp_adsr: [0.0; 4],
            filter_adsr: [0.0; 4],
            left: Lowpass::default(),
            right: Lowpass::default(),
            noise: Random(seed),
            control_counter: 0,
        }
    }

    fn is_active(&self) -> bool {
        self.amp_env.is_active()
    }

    fn start(&mut self, note: u8, velocity: f32, sound: Sound, lean: f32, order: u64, random: &mut Random) {
        self.sound = sound;
        self.note = note;
        self.started = order;
        self.released = false;
        self.pedalled = false;
        self.level = 0.35 + 0.65 * velocity;
        self.velocity_cutoff = sound.velocity_octaves * (velocity - 0.6);

        // A different starting phase per note keeps stacked chord tones from phasing identically.
        // Frequency-modulated sounds start in phase so every note has the same attack.
        let modulated = sound.fm > 0.0;
        self.phase1 = if modulated { 0.0 } else { random.next_f32() };
        self.phase2 = if modulated { 0.0 } else { random.next_f32() };
        self.phase_sub = random.next_f32();
        self.vibrato_phase = random.next_f32();
        self.pwm_phase = random.next_f32();
        self.vibrato_fade = 0.0;
        self.lean = lean;
        self.left = Lowpass::default();
        self.right = Lowpass::default();
        self.filter_level = 0.0;
        self.control_counter = 0;

        // Restart from silence so a stolen voice does not carry its old level over.
        self.amp_env = Envelope::new();
        self.filter_env = Envelope::new();
        self.amp_env.note_on();
        self.filter_env.note_on();
    }

    fn release(&mut self) {
        self.released = true;
        self.pedalled = false;
        self.amp_env.note_off();
        self.filter_env.note_off();
    }

    fn render(&mut self, left: &mut [f32], right: &mut [f32], sample_rate: f32, settings: &SynthSettings, bend: f32) {
        let sound = self.sound;
        let dt = 1.0 / sample_rate;

        let base_inc1 = 440.0 * 2f32.powf((self.note as f32 + bend - 69.0) / 12.0) / sample_rate;
        let base_inc2 = base_inc1 * 2f32.powf((sound.semitones2 + sound.detune_cents * 0.01) / 12.0);
        let k = 2.0 - 1.9 * sound.resonance;
        let key_octaves = sound.key_track * (self.note as f32 - 60.0) / 12.0;
        let fm_depth = sound.fm * self.level / TAU;
        let control_dt = CONTROL_INTERVAL as f32 / sample_rate;

        for (l, r) in left.iter_mut().zip(right.iter_mut()) {
            if self.control_counter == 0 {
                // Slow-moving things only need updating every few samples.
                let attack_scale = 4f32.powf(settings.attack_trim);
                let release_scale = 4f32.powf(settings.release_trim);
                self.amp_adsr = [sound.amp[0] * attack_scale, sound.amp[1], sound.amp[2], sound.amp[3] * release_scale];
                self.filter_adsr =
                    [sound.filt[0] * attack_scale, sound.filt[1], sound.filt[2], sound.filt[3] * release_scale];

                let mut vibrato = 1.0;
                if sound.vibrato_cents > 0.0 {
                    self.vibrato_phase = (self.vibrato_phase + control_dt * sound.vibrato_hz).fract();
                    self.vibrato_fade = (self.vibrato_fade + control_dt / 0.35).min(1.0);
                    vibrato = 2f32
                        .powf(sound.vibrato_cents / 1200.0 * self.vibrato_fade * (TAU * self.vibrato_phase).sin());
                }
                self.inc1 = base_inc1 * vibrato;
                self.inc2 = base_inc2 * vibrato;

                self.pulse_width = if sound.pwm > 0.0 {
                    self.pwm_phase = (self.pwm_phase + control_dt * 0.35).fract();
                    0.5 + sound.pwm * (TAU * self.pwm_phase).sin()
                } else {
                    0.5
                };

                let octaves =
                    settings.tone * 3.0 + key_octaves + self.velocity_cutoff + sound.env_octaves * self.filter_level;
                let cutoff = (sound.cutoff_hz * 2f32.powf(octaves)).clamp(40.0, sample_rate * 0.45);
                let g = (PI * cutoff / sample_rate).tan();
                let a1 = 1.0 / (1.0 + g * (g + k));
                let a2 = g * a1;
                self.coeffs = [a1, a2, g * a2];
            }
            self.control_counter = (self.control_counter + 1) % CONTROL_INTERVAL;

            self.filter_level = self.filter_env.next(&self.filter_adsr, dt);

            let raw2 = oscillator(sound.wave2, self.phase2, self.inc2, self.pulse_width);

            let mut carrier_phase = self.phase1;
            if fm_depth > 0.0 {
                // The modulation fades with the filter envelope: bright attack, mellow tail.
                carrier_phase += fm_depth * (0.12 + 0.88 * self.filter_level) * raw2;
                carrier_phase -= carrier_phase.floor();
            }

            let osc1 = oscillator(sound.wave1, carrier_phase, self.inc1, self.pulse_width);
            let osc2 = raw2 * sound.mix2;
            let mut centre = osc1 + osc2;

            if sound.sub > 0.0 {
                centre += sound.sub * (TAU * self.phase_sub).sin();
                self.phase_sub += self.inc1 * 0.5;
                if self.phase_sub >= 1.0 {
                    self.phase_sub -= 1.0;
                }
            }

            if sound.noise > 0.0 {
                let white = self.noise.next_f32() * 2.0 - 1.0;
                centre += sound.noise * (0.3 + 0.7 * self.filter_level) * white;
            }

            self.phase1 += self.inc1;
            if self.phase1 >= 1.0 {
                self.phase1 -= 1.0;
            }
            self.phase2 += self.inc2;
            if self.phase2 >= 1.0 {
                self.phase2 -= 1.0;
            }

            // The two oscillators pull to opposite sides for stereo width.
            let side = self.lean * (osc1 - osc2);
            let amp = self.amp_env.next(&self.amp_adsr, dt) * self.level * sound.gain;
            *l += self.left.process(centre + side, &self.coeffs) * amp;
            *r += self.right.process(centre - side, &self.coeffs) * amp;

            if !self.amp_env.is_active() {
                break;
            }
        }
    }
}

pub struct Synth {
    voices: Vec<Voice>,
    sample_rate: f32,
    settings: SynthSettings,
    order: u64,
    notes_started: u32,
    sustain_pedal: bool,
    bend_semitones: f32,
    random: Random,
}

pub const NUM_VOICES: usize = 24;

impl Synth {
    pub fn new(sample_rate: f32) -> Self {
        Self {
            voices: (0..NUM_VOICES).map(|i| Voice::new(0x9e37_79b9 ^ (i as u32).wrapping_mul(747_796_405))).collect(),
            sample_rate,
            settings: SynthSettings::default(),
            order: 0,
            notes_started: 0,
            sustain_pedal: false,
            bend_semitones: 0.0,
            random: Random(0x1234_5678),
        }
    }

    pub fn set_settings(&mut self, settings: SynthSettings) {
        self.settings = SynthSettings { sound: settings.sound.min(SOUNDS.len() - 1), ..settings };
    }

    pub fn note_on(&mut self, note: u8, velocity: u8) {
        // Re-striking a note that is still sounding lets the old one die away quickly.
        for voice in self.voices.iter_mut().filter(|v| v.is_active() && v.note == note && !v.released) {
            voice.release();
        }

        let index = self.free_voice();
        self.order += 1;
        self.notes_started = self.notes_started.wrapping_add(1);

        // Successive notes lean to alternate sides, so a chord spreads evenly across the stereo field.
        let lean = if self.notes_started & 1 != 0 { 0.22 } else { -0.22 };
        let sound = SOUNDS[self.settings.sound];
        self.voices[index].start(note, velocity as f32 / 127.0, sound, lean, self.order, &mut self.random);
    }

    pub fn note_off(&mut self, note: u8) {
        let pedal = self.sustain_pedal;
        for voice in self.voices.iter_mut().filter(|v| v.is_active() && v.note == note && !v.released) {
            if pedal {
                voice.pedalled = true;
            } else {
                voice.release();
            }
        }
    }

    pub fn set_sustain_pedal(&mut self, down: bool) {
        self.sustain_pedal = down;
        if !down {
            for voice in self.voices.iter_mut().filter(|v| v.pedalled) {
                voice.release();
            }
        }
    }

    pub fn set_pitch_bend(&mut self, semitones: f32) {
        self.bend_semitones = semitones.clamp(-12.0, 12.0);
    }

    /// A silent voice if there is one; otherwise the oldest released voice, then the oldest of all.
    fn free_voice(&self) -> usize {
        if let Some(index) = self.voices.iter().position(|v| !v.is_active()) {
            return index;
        }

        let oldest = |released_only: bool| {
            self.voices
                .iter()
                .enumerate()
                .filter(|(_, v)| !released_only || v.released)
                .min_by_key(|(_, v)| v.started)
                .map(|(i, _)| i)
        };

        oldest(true).or_else(|| oldest(false)).unwrap_or(0)
    }

    #[cfg(test)]
    pub fn active_voices(&self) -> usize {
        self.voices.iter().filter(|v| v.is_active()).count()
    }

    /// Adds the synth's output to `left` and `right`.
    pub fn render(&mut self, left: &mut [f32], right: &mut [f32]) {
        let (sample_rate, settings, bend) = (self.sample_rate, self.settings, self.bend_semitones);
        for voice in self.voices.iter_mut().filter(|v| v.is_active()) {
            voice.render(left, right, sample_rate, &settings, bend);
        }
    }
}
