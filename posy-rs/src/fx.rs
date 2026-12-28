//! Effects: chorus, tempo-synced delay and reverb.

use std::f32::consts::TAU;

/// Moves a value toward its target a little each sample, to avoid zipper noise.
#[derive(Clone, Copy)]
pub struct Smoothed {
    value: f32,
    target: f32,
    step: f32,
    per_second: f32,
}

impl Smoothed {
    /// Reaches a target one unit away in `seconds`.
    pub fn new(initial: f32, sample_rate: f32, seconds: f32) -> Self {
        Self { value: initial, target: initial, step: 0.0, per_second: 1.0 / (seconds * sample_rate) }
    }

    pub fn set_target(&mut self, target: f32) {
        if target != self.target {
            self.target = target;
            self.step = (target - self.value).abs() * self.per_second;
        }
    }

    pub fn is_idle_at(&self, value: f32) -> bool {
        self.value == value && self.target == value
    }

    pub fn next(&mut self) -> f32 {
        if self.value < self.target {
            self.value = (self.value + self.step).min(self.target);
        } else if self.value > self.target {
            self.value = (self.value - self.step).max(self.target);
        }
        self.value
    }
}

/// A delay line read with linear interpolation.
struct Line {
    data: Vec<f32>,
    write: usize,
}

impl Line {
    fn new(len: usize) -> Self {
        Self { data: vec![0.0; len.max(4)], write: 0 }
    }

    fn push(&mut self, value: f32) {
        self.data[self.write] = value;
        self.write = (self.write + 1) % self.data.len();
    }

    /// The value `delay` samples before the next write.
    fn read(&self, delay: f32) -> f32 {
        let len = self.data.len();
        let delay = delay.clamp(1.0, (len - 2) as f32);
        let whole = delay as usize;
        let frac = delay - whole as f32;
        let a = self.data[(self.write + len - whole) % len];
        let b = self.data[(self.write + len - whole - 1) % len];
        a + (b - a) * frac
    }

    fn clear(&mut self) {
        self.data.fill(0.0);
    }
}

/// Stereo chorus: one slowly swept delay per side, a quarter cycle apart.
pub struct Chorus {
    lines: [Line; 2],
    phase: f32,
    sample_rate: f32,
    mix: Smoothed,
}

impl Chorus {
    const RATE_HZ: f32 = 0.5;
    const CENTRE_MS: f32 = 9.0;
    const DEPTH_MS: f32 = 2.0;

    pub fn new(sample_rate: f32) -> Self {
        let len = (sample_rate * 0.05) as usize;
        Self {
            lines: [Line::new(len), Line::new(len)],
            phase: 0.0,
            sample_rate,
            mix: Smoothed::new(0.0, sample_rate, 0.05),
        }
    }

    /// `amount` is 0..1.
    pub fn process(&mut self, left: &mut [f32], right: &mut [f32], amount: f32) {
        self.mix.set_target(amount * 0.6);
        let per_ms = self.sample_rate / 1000.0;
        let inc = Self::RATE_HZ / self.sample_rate;

        for (l, r) in left.iter_mut().zip(right.iter_mut()) {
            let mix = self.mix.next();
            self.lines[0].push(*l);
            self.lines[1].push(*r);

            let sweep_l = (TAU * self.phase).sin();
            let sweep_r = (TAU * (self.phase + 0.25)).sin();
            self.phase = (self.phase + inc).fract();

            let wet_l = self.lines[0].read((Self::CENTRE_MS + Self::DEPTH_MS * sweep_l) * per_ms);
            let wet_r = self.lines[1].read((Self::CENTRE_MS + Self::DEPTH_MS * sweep_r) * per_ms);
            *l = *l * (1.0 - mix) + wet_l * mix;
            *r = *r * (1.0 - mix) + wet_r * mix;
        }
    }
}

/// Echo: a dotted eighth on the left and a quarter note on the right.
pub struct Delay {
    lines: [Line; 2],
    damp: [f32; 2],
    sample_rate: f32,
    mix: Smoothed,
    has_content: bool,
}

impl Delay {
    const FEEDBACK: f32 = 0.38;

    pub fn new(sample_rate: f32) -> Self {
        let len = (sample_rate * 2.0) as usize + 4;
        Self {
            lines: [Line::new(len), Line::new(len)],
            damp: [0.0; 2],
            sample_rate,
            mix: Smoothed::new(0.0, sample_rate, 0.05),
            has_content: false,
        }
    }

    /// `amount` is 0..1.
    pub fn process(&mut self, left: &mut [f32], right: &mut [f32], amount: f32, bpm: f64) {
        self.mix.set_target(amount);

        if self.mix.is_idle_at(0.0) {
            // Delay is off: keep the lines empty so no stale echo comes back later.
            if self.has_content {
                self.lines.iter_mut().for_each(Line::clear);
                self.damp = [0.0; 2];
                self.has_content = false;
            }
            return;
        }

        self.has_content = true;
        let beat = (60.0 / bpm.max(20.0)) as f32 * self.sample_rate;
        let times = [beat * 0.75, beat];

        for (l, r) in left.iter_mut().zip(right.iter_mut()) {
            let mix = self.mix.next();
            for (ch, sample) in [l, r].into_iter().enumerate() {
                let echo = self.lines[ch].read(times[ch]);
                self.damp[ch] += 0.35 * (echo - self.damp[ch]);
                self.lines[ch].push(*sample + self.damp[ch] * Self::FEEDBACK);
                *sample += echo * mix * 0.6;
            }
        }
    }
}

struct Comb {
    buffer: Vec<f32>,
    index: usize,
    last: f32,
}

impl Comb {
    fn new(len: usize) -> Self {
        Self { buffer: vec![0.0; len.max(1)], index: 0, last: 0.0 }
    }

    fn process(&mut self, input: f32, damp: f32, feedback: f32) -> f32 {
        let output = self.buffer[self.index];
        self.last = output * (1.0 - damp) + self.last * damp;
        self.buffer[self.index] = input + self.last * feedback;
        self.index = (self.index + 1) % self.buffer.len();
        output
    }
}

struct AllPass {
    buffer: Vec<f32>,
    index: usize,
}

impl AllPass {
    fn new(len: usize) -> Self {
        Self { buffer: vec![0.0; len.max(1)], index: 0 }
    }

    fn process(&mut self, input: f32) -> f32 {
        let buffered = self.buffer[self.index];
        self.buffer[self.index] = input + buffered * 0.5;
        self.index = (self.index + 1) % self.buffer.len();
        buffered - input
    }
}

/// Stereo reverb: the classic Freeverb layout of parallel combs into series all-passes.
pub struct Reverb {
    combs: [Vec<Comb>; 2],
    all_passes: [Vec<AllPass>; 2],
    wet: Smoothed,
    dry: Smoothed,
}

impl Reverb {
    const COMB_TUNINGS: [usize; 8] = [1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617];
    const ALL_PASS_TUNINGS: [usize; 4] = [556, 441, 341, 225];
    const STEREO_SPREAD: usize = 23;
    const ROOM_SIZE: f32 = 0.72;
    const DAMPING: f32 = 0.45;
    const INPUT_GAIN: f32 = 0.015;

    pub fn new(sample_rate: f32) -> Self {
        let scale = |len: usize| (len as f32 * sample_rate / 44100.0) as usize;
        let side = |spread: usize| {
            (
                Self::COMB_TUNINGS.iter().map(|&t| Comb::new(scale(t + spread))).collect::<Vec<_>>(),
                Self::ALL_PASS_TUNINGS.iter().map(|&t| AllPass::new(scale(t + spread))).collect::<Vec<_>>(),
            )
        };
        let (combs_l, all_l) = side(0);
        let (combs_r, all_r) = side(Self::STEREO_SPREAD);

        Self {
            combs: [combs_l, combs_r],
            all_passes: [all_l, all_r],
            wet: Smoothed::new(0.0, sample_rate, 0.05),
            dry: Smoothed::new(1.0, sample_rate, 0.05),
        }
    }

    /// `amount` is 0..1.
    pub fn process(&mut self, left: &mut [f32], right: &mut [f32], amount: f32) {
        self.wet.set_target(0.9 * amount);
        self.dry.set_target(1.0 - 0.25 * amount);

        let feedback = Self::ROOM_SIZE * 0.28 + 0.7;
        let damp = Self::DAMPING * 0.4;

        for (l, r) in left.iter_mut().zip(right.iter_mut()) {
            let input = (*l + *r) * Self::INPUT_GAIN;
            let mut out = [0.0f32; 2];

            for (ch, sum) in out.iter_mut().enumerate() {
                for comb in &mut self.combs[ch] {
                    *sum += comb.process(input, damp, feedback);
                }
                for all_pass in &mut self.all_passes[ch] {
                    *sum = all_pass.process(*sum);
                }
            }

            let (wet, dry) = (self.wet.next(), self.dry.next());
            *l = *l * dry + out[0] * wet;
            *r = *r * dry + out[1] * wet;
        }
    }
}
