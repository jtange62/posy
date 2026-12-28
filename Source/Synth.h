// Posy's built-in sound: a small two-oscillator polysynth with a filter per voice.
// Oscillator 2 can also frequency-modulate oscillator 1, which is where the
// electric-piano and bell sounds come from.
#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <atomic>
#include <cmath>

namespace posy
{

enum Wave { sine = 0, triangle, saw, square };

struct SoundPreset
{
    const char* name;
    Wave wave1, wave2;
    float semitones2;      // oscillator 2 pitch offset
    float detuneCents;     // oscillator 2 detune
    float mix2;            // oscillator 2 level, 0..1
    float cutoffHz;        // filter cutoff at middle C
    float keyTrack;        // how far the cutoff follows the key, 0..1
    float envOctaves;      // filter envelope depth
    float resonance;       // 0..1
    float ampA, ampD, ampS, ampR;
    float filtA, filtD, filtS, filtR;   // also shapes the FM amount and the noise
    float velocityOctaves; // how far velocity opens the filter
    float gain;
    float fm;              // how hard oscillator 2 modulates oscillator 1's phase (radians)
    float sub;             // level of a sine one octave below oscillator 1
    float pwm;             // pulse-width movement on square waves, 0..0.45
    float vibratoCents;    // vibrato depth; fades in after the note starts
    float vibratoHz;
    float noise;           // level of noise mixed in before the filter
};

inline constexpr std::array<SoundPreset, 17> soundPresets { {
    //  name            osc1      osc2      semi   det    mix    cutoff   key   env   res    amp A/D/S/R                 filter A/D/S/R               vel   gain   fm    sub   pwm    vib c/Hz     noise
    { "Felt Keys",    triangle, sine,     12.0f,  3.0f, 0.25f, 1400.0f, 0.5f, 2.2f, 0.10f, 0.003f, 1.6f, 0.20f, 0.45f, 0.001f, 0.50f, 0.10f, 0.45f, 1.6f, 0.24f, 0.0f, 0.0f, 0.00f,  0.0f, 0.0f, 0.000f },
    { "Warm Pad",     saw,      saw,       0.0f, 14.0f, 0.90f,  750.0f, 0.3f, 1.4f, 0.15f, 0.350f, 1.2f, 0.85f, 1.40f, 0.600f, 1.50f, 0.60f, 1.40f, 0.8f, 0.15f, 0.0f, 0.0f, 0.00f,  0.0f, 0.0f, 0.000f },
    { "Glass",        sine,     sine,     24.0f,  5.0f, 0.35f, 5000.0f, 0.2f, 0.5f, 0.05f, 0.002f, 2.4f, 0.00f, 1.30f, 0.001f, 1.00f, 0.00f, 1.30f, 1.0f, 0.20f, 0.0f, 0.0f, 0.00f,  0.0f, 0.0f, 0.000f },
    { "Soft Saw",     saw,      saw,       0.0f,  8.0f, 0.80f, 2200.0f, 0.4f, 1.0f, 0.10f, 0.012f, 0.6f, 0.75f, 0.35f, 0.010f, 0.60f, 0.50f, 0.35f, 1.2f, 0.16f, 0.0f, 0.0f, 0.00f,  0.0f, 0.0f, 0.000f },
    { "Reed Organ",   square,   sine,     12.0f,  2.0f, 0.50f, 2600.0f, 0.3f, 0.0f, 0.05f, 0.006f, 0.1f, 1.00f, 0.09f, 0.001f, 0.10f, 1.00f, 0.09f, 0.3f, 0.12f, 0.0f, 0.0f, 0.00f,  0.0f, 0.0f, 0.000f },
    { "Pluck",        saw,      square,    0.0f,  6.0f, 0.50f,  420.0f, 0.5f, 4.2f, 0.25f, 0.001f, 0.7f, 0.00f, 0.30f, 0.001f, 0.16f, 0.00f, 0.30f, 1.8f, 0.17f, 0.0f, 0.0f, 0.00f,  0.0f, 0.0f, 0.000f },
    { "Strings",      saw,      saw,      12.0f, 18.0f, 0.45f, 3200.0f, 0.3f, 0.6f, 0.05f, 0.140f, 0.8f, 0.90f, 0.65f, 0.200f, 1.00f, 0.80f, 0.65f, 0.9f, 0.16f, 0.0f, 0.0f, 0.00f,  5.0f, 5.3f, 0.000f },

    { "Tine Piano",   sine,     sine,      0.0f,  0.0f, 0.00f, 7000.0f, 0.3f, 0.0f, 0.00f, 0.002f, 2.8f, 0.00f, 0.35f, 0.001f, 0.90f, 0.10f, 0.35f, 0.5f, 0.24f, 1.7f, 0.0f, 0.00f,  0.0f, 0.0f, 0.000f },
    { "FM Bells",     sine,     sine,     21.7f,  0.0f, 0.00f, 9000.0f, 0.2f, 0.0f, 0.00f, 0.002f, 3.5f, 0.00f, 1.60f, 0.001f, 2.20f, 0.10f, 1.60f, 0.5f, 0.19f, 2.2f, 0.0f, 0.00f,  0.0f, 0.0f, 0.000f },
    { "Music Box",    sine,     sine,     24.0f,  0.0f, 0.10f, 9000.0f, 0.2f, 0.0f, 0.00f, 0.001f, 1.1f, 0.00f, 0.50f, 0.001f, 0.25f, 0.05f, 0.50f, 0.5f, 0.23f, 1.1f, 0.0f, 0.00f,  0.0f, 0.0f, 0.000f },
    { "Lo-Fi Keys",   triangle, sine,      0.0f, 10.0f, 0.60f,  950.0f, 0.4f, 1.2f, 0.20f, 0.004f, 1.3f, 0.15f, 0.40f, 0.001f, 0.40f, 0.10f, 0.40f, 1.2f, 0.19f, 0.0f, 0.0f, 0.00f, 14.0f, 0.9f, 0.015f },
    { "PWM Pad",      square,   saw,       0.0f,  9.0f, 0.45f, 1300.0f, 0.3f, 1.0f, 0.12f, 0.280f, 1.2f, 0.85f, 1.10f, 0.500f, 1.60f, 0.60f, 1.10f, 0.8f, 0.14f, 0.0f, 0.0f, 0.32f,  4.0f, 5.0f, 0.000f },
    { "Hollow Pad",   square,   triangle, 12.0f,  5.0f, 0.60f, 1000.0f, 0.4f, 0.8f, 0.10f, 0.400f, 1.0f, 0.90f, 1.50f, 0.700f, 1.50f, 0.70f, 1.50f, 0.6f, 0.12f, 0.0f, 0.3f, 0.00f,  0.0f, 0.0f, 0.000f },
    { "Brass",        saw,      saw,       0.0f,  7.0f, 0.70f,  500.0f, 0.4f, 2.6f, 0.15f, 0.040f, 0.3f, 0.85f, 0.22f, 0.070f, 0.45f, 0.55f, 0.25f, 1.6f, 0.17f, 0.0f, 0.0f, 0.00f,  6.0f, 5.2f, 0.000f },
    { "Breath",       sine,     triangle, 12.0f,  2.0f, 0.18f, 2400.0f, 0.5f, 0.4f, 0.05f, 0.070f, 0.3f, 0.90f, 0.25f, 0.050f, 0.40f, 0.60f, 0.25f, 0.8f, 0.20f, 0.0f, 0.0f, 0.00f,  9.0f, 4.8f, 0.120f },
    { "Poly Stab",    saw,      square,   12.0f,  8.0f, 0.50f,  700.0f, 0.4f, 3.2f, 0.30f, 0.002f, 0.35f, 0.30f, 0.20f, 0.001f, 0.22f, 0.15f, 0.20f, 1.5f, 0.19f, 0.0f, 0.0f, 0.00f,  0.0f, 0.0f, 0.000f },
    { "Drawbars",     sine,     sine,     19.02f, 0.0f, 0.40f, 6000.0f, 0.2f, 0.0f, 0.00f, 0.005f, 0.1f, 1.00f, 0.08f, 0.001f, 0.10f, 1.00f, 0.08f, 0.2f, 0.13f, 0.0f, 0.6f, 0.00f,  3.0f, 6.2f, 0.000f }
} };

/** Settings shared by every voice. Written on the audio thread before rendering. */
struct SynthSettings
{
    int sound = 0;
    float tone = 0.0f;         // -1..1, three octaves of cutoff either way
    float attackTrim = 0.0f;   // -1..1, quarter to four times the preset attack
    float releaseTrim = 0.0f;  // -1..1, quarter to four times the preset release
    mutable unsigned notesStarted = 0;  // counts notes, so successive notes alternate sides
};

struct PosySound final : juce::SynthesiserSound
{
    bool appliesToNote (int) override    { return true; }
    bool appliesToChannel (int) override { return true; }
};

class PosyVoice final : public juce::SynthesiserVoice
{
public:
    explicit PosyVoice (const SynthSettings& sharedSettings) : shared (sharedSettings) {}

    bool canPlaySound (juce::SynthesiserSound* s) override { return dynamic_cast<PosySound*> (s) != nullptr; }

    void startNote (int midiNote, float noteVelocity, juce::SynthesiserSound*, int pitchWheel) override
    {
        preset = soundPresets[(size_t) juce::jlimit (0, (int) soundPresets.size() - 1, shared.sound)];
        note = midiNote;
        level = 0.35f + 0.65f * noteVelocity;
        velocityCutoff = preset.velocityOctaves * (noteVelocity - 0.6f);
        pitchWheelMoved (pitchWheel);

        // A different starting phase per note keeps stacked chord tones from phasing identically.
        // Frequency-modulated sounds start in phase so every note has the same attack.
        const bool modulated = preset.fm > 0.0f;
        phase1 = modulated ? 0.0f : random.nextFloat();
        phase2 = modulated ? 0.0f : random.nextFloat();
        phaseSub = random.nextFloat();
        vibratoPhase = random.nextFloat();
        pwmPhase = random.nextFloat();
        vibratoFade = 0.0f;

        // Successive notes lean to alternate sides, so a chord spreads evenly across the stereo field.
        lean = (shared.notesStarted++ & 1u) != 0 ? 0.22f : -0.22f;
        ic1L = ic2L = ic1R = ic2R = 0.0f;

        const double sr = getSampleRate();
        ampEnv.setSampleRate (sr);
        filterEnv.setSampleRate (sr);
        keyDown = true;
        updateEnvelopes();
        ampEnv.noteOn();
        filterEnv.noteOn();
        filterLevel = 0.0f;
        controlCounter = 0;
    }

    void stopNote (float, bool allowTailOff) override
    {
        if (allowTailOff)
        {
            updateEnvelopes();
            keyDown = false;
            ampEnv.noteOff();
            filterEnv.noteOff();
        }
        else
        {
            ampEnv.reset();
            filterEnv.reset();
            clearCurrentNote();
        }
    }

    void pitchWheelMoved (int value) override
    {
        bendSemitones = 2.0f * ((float) value - 8192.0f) / 8192.0f;
    }

    void controllerMoved (int, int) override {}

    void renderNextBlock (juce::AudioBuffer<float>& buffer, int start, int numSamples) override
    {
        if (! isVoiceActive())
            return;

        const float sr = (float) getSampleRate();
        auto* left = buffer.getWritePointer (0);
        auto* right = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;

        const float baseInc1 = 440.0f * std::pow (2.0f, ((float) note + bendSemitones - 69.0f) / 12.0f) / sr;
        const float baseInc2 = baseInc1 * std::pow (2.0f, (preset.semitones2 + preset.detuneCents * 0.01f) / 12.0f);

        const float k = 2.0f - 1.9f * preset.resonance;
        const float keyOctaves = preset.keyTrack * ((float) note - 60.0f) / 12.0f;
        const float fmDepth = preset.fm * level / juce::MathConstants<float>::twoPi;
        constexpr float controlInterval = 16.0f;

        for (int i = 0; i < numSamples; ++i)
        {
            if (controlCounter == 0)
            {
                // Slow-moving things only need updating every few samples.
                updateEnvelopes();

                float vibrato = 1.0f;
                if (preset.vibratoCents > 0.0f)
                {
                    vibratoPhase += controlInterval * preset.vibratoHz / sr;
                    vibratoPhase -= std::floor (vibratoPhase);
                    vibratoFade = juce::jmin (1.0f, vibratoFade + controlInterval / (0.35f * sr));
                    vibrato = std::pow (2.0f, preset.vibratoCents / 1200.0f * vibratoFade
                                                  * std::sin (juce::MathConstants<float>::twoPi * vibratoPhase));
                }

                inc1 = baseInc1 * vibrato;
                inc2 = baseInc2 * vibrato;

                if (preset.pwm > 0.0f)
                {
                    pwmPhase += controlInterval * 0.35f / sr;
                    pwmPhase -= std::floor (pwmPhase);
                    pulseWidth = 0.5f + preset.pwm * std::sin (juce::MathConstants<float>::twoPi * pwmPhase);
                }
                else
                {
                    pulseWidth = 0.5f;
                }

                const float octaves = shared.tone * 3.0f + keyOctaves + velocityCutoff + preset.envOctaves * filterLevel;
                const float cutoff = juce::jlimit (40.0f, sr * 0.45f, preset.cutoffHz * std::pow (2.0f, octaves));
                const float g = std::tan (juce::MathConstants<float>::pi * cutoff / sr);
                a1 = 1.0f / (1.0f + g * (g + k));
                a2 = g * a1;
                a3 = g * a2;
            }

            controlCounter = (controlCounter + 1) & 15;
            filterLevel = filterEnv.getNextSample();

            const float raw2 = oscillator (preset.wave2, phase2, inc2, pulseWidth);

            float carrierPhase = phase1;
            if (fmDepth > 0.0f)
            {
                // The modulation fades with the filter envelope: bright attack, mellow tail.
                carrierPhase += fmDepth * (0.12f + 0.88f * filterLevel) * raw2;
                carrierPhase -= std::floor (carrierPhase);
            }

            const float osc1 = oscillator (preset.wave1, carrierPhase, inc1, pulseWidth);
            const float osc2 = raw2 * preset.mix2;

            float centre = osc1 + osc2;

            if (preset.sub > 0.0f)
            {
                centre += preset.sub * std::sin (juce::MathConstants<float>::twoPi * phaseSub);
                phaseSub += inc1 * 0.5f;
                if (phaseSub >= 1.0f) phaseSub -= 1.0f;
            }

            if (preset.noise > 0.0f)
            {
                noiseState = noiseState * 1664525u + 1013904223u;
                const float white = (float) (noiseState >> 8) * (2.0f / 16777216.0f) - 1.0f;
                centre += preset.noise * (0.3f + 0.7f * filterLevel) * white;
            }

            phase1 += inc1; if (phase1 >= 1.0f) phase1 -= 1.0f;
            phase2 += inc2; if (phase2 >= 1.0f) phase2 -= 1.0f;

            // The two oscillators pull to opposite sides for stereo width.
            const float side = lean * (osc1 - osc2);
            const float l = lowpass (centre + side, ic1L, ic2L);
            const float r = lowpass (centre - side, ic1R, ic2R);

            const float amp = ampEnv.getNextSample() * level * preset.gain;
            left[start + i] += l * amp;
            if (right != nullptr)
                right[start + i] += r * amp;

            if (! ampEnv.isActive())
            {
                clearCurrentNote();
                break;
            }
        }
    }

private:
    void updateEnvelopes()
    {
        // Once the key is up the release is already under way: setting the envelope
        // again would restart its release rate and cut decaying sounds off dead.
        if (! keyDown)
            return;

        const float attackScale = std::pow (4.0f, shared.attackTrim);
        const float releaseScale = std::pow (4.0f, shared.releaseTrim);

        ampEnv.setParameters ({ preset.ampA * attackScale, preset.ampD, preset.ampS, preset.ampR * releaseScale });
        filterEnv.setParameters ({ preset.filtA * attackScale, preset.filtD, preset.filtS, preset.filtR * releaseScale });
    }

    static float polyBlep (float t, float dt)
    {
        if (t < dt)
        {
            t /= dt;
            return t + t - t * t - 1.0f;
        }

        if (t > 1.0f - dt)
        {
            t = (t - 1.0f) / dt;
            return t * t + t + t + 1.0f;
        }

        return 0.0f;
    }

    static float oscillator (Wave wave, float phase, float inc, float width)
    {
        switch (wave)
        {
            case saw:
                return 2.0f * phase - 1.0f - polyBlep (phase, inc);

            case square:
            {
                // A pulse wave; width 0.5 is a square. The offset keeps it centred on zero.
                float falling = phase + 1.0f - width;
                if (falling >= 1.0f) falling -= 1.0f;
                return (phase < width ? 1.0f : -1.0f) + polyBlep (phase, inc) - polyBlep (falling, inc)
                       - (2.0f * width - 1.0f);
            }

            case triangle:
                return 4.0f * std::abs (phase - 0.5f) - 1.0f;

            case sine:
            default:
                return std::sin (juce::MathConstants<float>::twoPi * phase);
        }
    }

    float lowpass (float in, float& ic1, float& ic2) const
    {
        const float v3 = in - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        return v2;
    }

    const SynthSettings& shared;
    SoundPreset preset = soundPresets[0];
    juce::ADSR ampEnv, filterEnv;
    juce::Random random;

    int note = 60;
    float level = 1.0f;
    float velocityCutoff = 0.0f;
    float bendSemitones = 0.0f;
    float phase1 = 0.0f, phase2 = 0.0f, phaseSub = 0.0f;
    float inc1 = 0.0f, inc2 = 0.0f;
    float vibratoPhase = 0.0f, vibratoFade = 0.0f;
    float pwmPhase = 0.0f, pulseWidth = 0.5f;
    float lean = 0.22f;
    float filterLevel = 0.0f;
    float a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;
    float ic1L = 0.0f, ic2L = 0.0f, ic1R = 0.0f, ic2R = 0.0f;
    juce::uint32 noiseState = 0x9e3779b9u;
    int controlCounter = 0;
    bool keyDown = false;
};

} // namespace posy
