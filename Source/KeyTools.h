// The key section: the chords that fit a key, where they sit on the circle of
// fifths, a set of common progressions, and the player that steps through one.
// No JUCE dependency, like the chord engine.
#pragma once

#include "ChordEngine.h"

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace posy
{

enum class Triad { Major, Minor, Dim, Aug };

/** The triad in a chord, from its intervals above the root (bit i = i semitones). */
std::optional<Triad> triadFromIntervals (uint32_t intervalMask);

/** C, Dm, B°, Eb+ (UTF-8). */
std::string triadName (int rootPitchClass, Triad);

/** The chord built on one degree of a key. */
struct KeyChord
{
    int degree = 0;              // 0 = the tonic ... 6
    int root = 0;                // pitch class, 0 = C
    Triad triad = Triad::Major;
    int note = 60;               // the key to press for this chord

    std::string name() const     { return triadName (root, triad); }
    std::string numeral() const; // I, ii, vii°, III+ (UTF-8)
};

/** The seven chords of a key, from the tonic up. */
std::array<KeyChord, 7> chordsInKey (int keyRoot, Scale);

/** True for the scales whose home chord is minor. */
bool isMinorScale (Scale);

//==============================================================================
/** The three rings of the circle, from the outside in. */
enum class Ring { Major, Minor, Dim };

struct CirclePlace
{
    Ring ring = Ring::Major;
    int position = 0;            // 0 = the top, then clockwise in fifths

    bool operator== (const CirclePlace& other) const { return ring == other.ring && position == other.position; }
};

/** The root (pitch class) of the chord at a place on the circle: C, G, D ... on
    the outer ring, each with its relative minor inside it and the diminished
    chord that leads to its neighbour inside that (B° sits under G). */
int circleRoot (Ring, int position);

/** Where a chord sits on the circle. Augmented chords have no place on it. */
std::optional<CirclePlace> circlePlace (int rootPitchClass, Triad);

//==============================================================================
struct Progression
{
    static constexpr int maxSteps = 16;

    const char* id;              // stable name used when saving
    const char* name;
    bool minor;                  // whether it belongs to minor keys or major ones
    int numDegrees;
    int degrees[maxSteps];       // scale degrees, 0 = the tonic; one bar each
};

/** The built-in progressions. */
const std::vector<Progression>& progressions();

/** The place of a progression in the list, or -1. */
int progressionIndex (const std::string& id);

/** The chords of a progression in a key, one per bar. */
std::vector<KeyChord> progressionChords (const Progression&, int keyRoot, Scale);

/** "Pop   I – V – vi – IV" (UTF-8); long progressions show their name alone. */
std::string progressionLabel (const Progression&, Scale);

/** Plays a progression by pressing one key per bar, in time with the tempo. */
class ProgressionPlayer
{
public:
    struct Event
    {
        int time = 0;            // sample offset within the block
        int note = 60;
        bool down = false;
    };

    static constexpr double beatsPerStep = 4.0;
    static constexpr int maxEvents = 64;

    /** Works out this block's key presses. `numNotes` is 0 when stopped.
        Returns how many events were written to `events` (room for maxEvents). */
    int process (const int* notes, int numNotes, int numSamples, double sampleRate, double bpm, Event* events);

    /** The step being played, or -1. */
    int step() const { return held >= 0 ? currentStep : -1; }

private:
    void press (int note, int time, Event* events, int& count);

    int held = -1;
    int currentStep = 0;
    double position = 0.0;       // samples into the current step
};

} // namespace posy
