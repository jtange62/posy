// Posy chord engine: turns one played key plus a chord quality, extensions and
// voicing settings into the notes of a chord. No JUCE dependency, so it can be
// unit-tested on its own.
#pragma once

#include <array>
#include <cstdint>
#include <string>

namespace posy
{

enum class Quality { Auto = 0, Major, Minor, Sus, Dim };

enum Extension : unsigned
{
    ext6    = 1u << 0,
    extMin7 = 1u << 1,
    extMaj7 = 1u << 2,
    ext9    = 1u << 3
};

enum class Scale { Major = 0, Minor, Dorian, Mixolydian, Lydian, Phrygian, HarmonicMinor };

enum class VoicingMode { VoiceLead = 0, FollowKey };
enum class Spread { Close = 0, Open, Wide };

struct ChordSpec
{
    int root = 60;                    // the key that was played (MIDI note)
    Quality quality = Quality::Auto;  // Auto = major, or diatonic when key lock is on
    unsigned extensions = 0;          // bitmask of Extension
    bool keyLock = false;
    int keyRoot = 0;                  // 0 = C ... 11 = B
    Scale scale = Scale::Major;
    VoicingMode voicingMode = VoicingMode::VoiceLead;
    float voicing = 0.5f;             // 0..1: register (voice-lead) or inversion (follow key)
    Spread spread = Spread::Close;
    bool bass = true;
};

struct Chord
{
    static constexpr int maxNotes = 8;

    std::array<int, maxNotes> notes {};  // ascending MIDI notes, bass note (if any) first
    int numNotes = 0;
    int bassNote = -1;                   // -1 when there is no separate bass note
    int rootPitchClass = 0;
    uint32_t intervalMask = 0;           // bit i set = interval of i semitones above the root

    bool contains (int note) const
    {
        for (int i = 0; i < numNotes; ++i)
            if (notes[(size_t) i] == note)
                return true;
        return false;
    }
};

/** Builds the chord for a spec. */
Chord buildChord (const ChordSpec& spec);

/** Semitones above the tonic for each of the seven degrees of a scale. */
std::array<int, 7> scaleIntervals (Scale);

/** "C", "C#", ... for a pitch class 0..11. */
const char* pitchClassName (int pitchClass);

/** Chord symbol such as "Cm9" or "F#maj7" from a root pitch class and interval mask. */
std::string chordName (int rootPitchClass, uint32_t intervalMask);

/** Note name with octave, middle C = C4. */
std::string noteName (int midiNote);

} // namespace posy
