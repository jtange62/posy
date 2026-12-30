// The key section: the chords that fit a key, where they sit on the circle of
// fifths, a set of common progressions, the player that steps through one, and
// the MIDI clip of one for dragging into a DAW.
// No JUCE dependency, like the chord engine.
#pragma once

#include "ChordEngine.h"

#include <array>
#include <cstdint>
#include <limits>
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
    unsigned extensions = 0;     // Extension bits a progression adds (sevenths, ninths)
    uint32_t intervals = 0;      // every interval in the chord, bit i = i semitones

    std::string name() const;    // C, Dm, B°, Eb+ (UTF-8); with extensions Dm7, Cmaj9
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
    const char* genre;           // one of progressionGenres()
    bool minor;                  // whether it belongs to minor keys or major ones
    int numDegrees;
    int degrees[maxSteps];       // scale degrees, 0 = the tonic; one bar each
    const char* colours;         // one character per bar: '7' adds the key's seventh,
                                 // '9' its seventh and ninth; anything else, or none, a triad
};

/** The built-in progressions, grouped by genre. */
const std::vector<Progression>& progressions();

/** The genres, in the order they are listed. */
const std::vector<const char*>& progressionGenres();

/** The Extension bits one bar of a progression adds to its chord. */
unsigned progressionExtensions (const Progression&, int step);

/** What a progression presses for one bar: a key, and what to add to its chord. */
struct ProgressionStep
{
    int note = 60;
    unsigned extensions = 0;
};

/** The keys a progression presses in a key. Writes up to Progression::maxSteps
    steps and returns how many. Does not allocate. */
int progressionSteps (const Progression&, int keyRoot, Scale, ProgressionStep* steps);

/** The place of a progression in the list, or -1. */
int progressionIndex (const std::string& id);

/** The chords of a progression in a key, one per bar. */
std::vector<KeyChord> progressionChords (const Progression&, int keyRoot, Scale);

/** "Pop   I – V – vi – IV" (UTF-8); long progressions show their name alone. */
std::string progressionLabel (const Progression&, Scale);

//==============================================================================
/** One hit of a chord rhythm, in sixteenths of a 4/4 bar. */
struct RhythmHit
{
    float start = 0.0f;
    float length = 16.0f;        // a hit that reaches sixteen lasts to the end of the bar, whatever its length
};

/** When in the bar a progression strikes its chord, and for how long. */
struct Rhythm
{
    static constexpr int maxHits = 16;

    const char* id;              // stable name used when saving
    const char* name;
    const char* group;           // one of rhythmGroups()
    int numHits;
    RhythmHit hits[maxHits];     // in order, not overlapping
};

/** The built-in rhythms. The first is "Held": the chord lasts the whole bar. */
const std::vector<Rhythm>& rhythms();

/** The groups the rhythms are listed in, in order. */
const std::vector<const char*>& rhythmGroups();

/** The place of a rhythm in the list, or -1. */
int rhythmIndex (const std::string& id);

/** Plays a progression by pressing the bar's key on each hit of a rhythm, in time with the tempo. */
class ProgressionPlayer
{
public:
    struct Event
    {
        int time = 0;            // sample offset within the block
        int note = 60;
        bool down = false;
        unsigned extensions = 0; // for a key going down: what to add to its chord
    };

    static constexpr double beatsPerStep = 4.0;
    static constexpr int maxEvents = 64;

    /** Works out this block's key presses, counting bars for itself. `numSteps`
        is 0 when stopped. With no rhythm the chord is held for the whole bar.
        Returns how many events were written to `events` (room for maxEvents). */
    int process (const ProgressionStep* steps, int numSteps, int numSamples, double sampleRate, double bpm,
                 Event* events, const Rhythm* rhythm = nullptr);

    /** The same, but following a host's timeline rather than counting for itself.
        At the start of the block the host is `beatsIntoBar` quarter notes into
        bar number `barIndex`, and a bar lasts `beatsPerBar` of them. Bar n plays
        step n of the progression, so the chords change on the host's bar lines
        and follow its loops and jumps. */
    int processSynced (const ProgressionStep* steps, int numSteps, int numSamples, double sampleRate, double bpm,
                       long long barIndex, double beatsIntoBar, double beatsPerBar,
                       Event* events, const Rhythm* rhythm = nullptr);

    /** The step being played, or -1. */
    int step() const { return active ? currentStep : -1; }

private:
    int stop (Event* events);
    int run (const ProgressionStep* steps, int numSteps, int numSamples, double samplesPerBeat,
             long long bar, double beatsIntoBar, double beatsPerBar, const Rhythm&, bool synced, Event* events);

    bool active = false;
    int held = -1;               // the key that is down, or -1 between hits
    unsigned heldExtensions = 0;
    int currentStep = 0;

    // What is sounding: which hit of which bar, in which rhythm, counted by whom.
    long long soundingBar = 0;
    int soundingHit = -1;
    const Rhythm* soundingRhythm = nullptr;
    bool soundingSynced = false;

    // The last point a key went down or up, to tell a block that starts a hair short of it.
    bool haveEdge = false;
    long long edgeBar = 0;
    double edgeBeat = 0.0;

    // This player's own count, when it is not following a host.
    long long ownBar = 0;
    double ownBeats = 0.0;
};

//==============================================================================
/** One note of a clip. Times are in beats (quarter notes) from the clip's start. */
struct ClipNote
{
    double start = 0.0;
    double length = 0.0;
    int note = 60;
    int velocity = 96;
};

/** major, minor, dorian ... */
const char* scaleName (Scale);

/** "Pop in G major", or with a rhythm other than the held one "Pop in G major (Offbeats)". */
std::string progressionClipName (const Progression&, int keyRoot, Scale, const Rhythm* = nullptr);

/** A progression as chords, one bar each, voiced the way the chord engine would
    voice them with these settings (the key comes from the settings too) and
    struck in the given rhythm. With no rhythm each chord is held for its bar. */
std::vector<ClipNote> progressionClip (const Progression&, const ChordSpec& settings, const Rhythm* = nullptr);

/** A standard MIDI file (one track, 480 ticks to the beat) holding the notes. */
std::vector<uint8_t> midiFileBytes (const std::vector<ClipNote>&, const std::string& trackName);

} // namespace posy
