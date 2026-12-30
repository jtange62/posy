// Turns incoming keys into outgoing chord notes: tracks the held root key and
// the chord keyswitches, and plays the chord as a block, a strum or an arpeggio.
#pragma once

#include "ChordEngine.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <atomic>

namespace posy
{

enum class PerformMode { Chord = 0, Strum, Arp };
enum class ArpPattern { Up = 0, Down, UpDown, Random };

struct PerformSettings
{
    ChordSpec spec;                       // root is ignored: it comes from the keys
    PerformMode mode = PerformMode::Chord;
    float strumMs = 35.0f;                // delay between strummed notes
    ArpPattern arpPattern = ArpPattern::Up;
    double arpStepBeats = 0.5;            // arp step length in quarter notes
    int arpOctaves = 1;
    bool keyswitches = true;              // low octave picks the chord type
};

class Performer
{
public:
    /** The keys that act as chord keyswitches when enabled (C2..C3, white keys). */
    static constexpr int keyswitchLow = 36;
    static constexpr int keyswitchHigh = 48;
    static constexpr int numKeyswitches = 8;

    /** Notes on this MIDI channel are keys the plugin presses itself (a playing progression, a chord
        held from the window). They are counted apart from keys played by hand, so letting one go
        does not let go of the same key held the other way. */
    static constexpr int ownChannel = 16;
    static constexpr std::array<int, numKeyswitches> keyswitchNotes { 36, 38, 40, 41, 43, 45, 47, 48 };

    /** Index into keyswitchNotes for a note, or -1. Order: Maj, Min, Sus, Dim, 6, m7, M7, 9. */
    static int keyswitchIndex (int note);

    /** Forgets all held keys and sounding notes without sending anything. */
    void reset();

    /** What a playing progression adds to the chords from a point in the block on. */
    struct ExtensionChange
    {
        int time = 0;              // sample offset within the block
        unsigned extensions = 0;   // bitmask of Extension
    };

    /** Reads keys from `in` and writes chord notes (plus passed-through controllers) to `out`.
        `changes` must be in time order; each takes effect ahead of the keys at its time. */
    void process (const juce::MidiBuffer& in, juce::MidiBuffer& out, int numSamples,
                  double sampleRate, double bpm, const PerformSettings& settings,
                  const ExtensionChange* changes = nullptr, int numChanges = 0);

    //==============================================================================
    // Read by the editor. Written on the audio thread.

    /** Bit 31 = a chord is held, bits 24..27 = root pitch class, bits 0..23 = interval mask. */
    std::atomic<uint32_t> displayChord { 0 };
    /** One bit per MIDI note currently sounding at the output. */
    std::atomic<uint64_t> soundingLow { 0 }, soundingHigh { 0 };
    /** One bit per held keyswitch. */
    std::atomic<uint32_t> heldKeyswitches { 0 };

private:
    struct Root { int note = 0; int velocity = 100; unsigned holders = 0; };  // holders: 1 = by hand, 2 = by the plugin
    struct Pending { int note = 0; int velocity = 100; int delay = 0; };

    void handleMessage (const juce::MidiMessage&, juce::MidiBuffer& out, int time);
    void advance (juce::MidiBuffer& out, int from, int to);
    void refresh (juce::MidiBuffer& out, int time, bool retrigger);
    void stopEverything (juce::MidiBuffer& out, int time);

    void noteOn (juce::MidiBuffer& out, int note, int velocity, int time);
    void noteOff (juce::MidiBuffer& out, int note, int time);

    void rebuildArpNotes();
    void arpStep (juce::MidiBuffer& out, int time);
    void stopArp (juce::MidiBuffer& out, int time);

    Quality effectiveQuality() const;
    unsigned effectiveExtensions() const;
    void publish();

    PerformSettings settings;
    bool haveSettings = false;
    double sampleRate = 44100.0;
    double stepSamples = 11025.0;

    std::array<Root, 16> roots {};
    int numRoots = 0;

    unsigned keyswitchMask = 0;
    unsigned progressionExtensions = 0;   // added by a playing progression
    std::array<int, 4> qualityStack {};   // held quality keyswitches, oldest first
    int numQualityHeld = 0;

    Chord chord;                           // chord for the current root (numNotes = 0 if none)
    int velocity = 100;

    std::array<bool, 128> on {};           // note is sounding at the output
    std::array<bool, 128> sustained {};    // note is held by the chord / strum / bass logic

    std::array<Pending, Chord::maxNotes> pending {};
    int numPending = 0;

    std::array<int, Chord::maxNotes * 3> arpNotes {};
    int numArpNotes = 0;
    bool arpRunning = false;
    int arpCounter = 0;
    int arpNote = -1;
    int arpLastIndex = -1;
    double arpToNext = 0.0;
    double arpGate = 0.0;
    uint32_t randomState = 0x2545f491u;
};

} // namespace posy
