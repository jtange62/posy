#pragma once

#include "KeyTools.h"
#include "MidiMap.h"
#include "ParamIds.h"
#include "Performer.h"
#include "Presets.h"
#include "Synth.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>

#include <array>
#include <vector>

class PosyProcessor final : public juce::AudioProcessor,
                            private juce::Timer
{
public:
    PosyProcessor();
    ~PosyProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Posy"; }
    bool acceptsMidi() const override           { return true; }
    bool producesMidi() const override          { return true; }
    bool isMidiEffect() const override          { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override                             { return 1; }
    int getCurrentProgram() override                          { return 0; }
    void setCurrentProgram (int) override                     {}
    const juce::String getProgramName (int) override          { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    /** Sets every setting from a preset and remembers it as the one loaded. */
    void applyPreset (const posy::Preset&, bool isUserPreset);
    /** Notes which preset the settings came from; an empty name means none. */
    void setLoadedPreset (const juce::String& name, bool isUserPreset);
    juce::String loadedPresetName() const;
    bool loadedPresetIsUser() const;
    posy::PresetValues currentValues() const;
    /** True if the settings are still what the preset holds. */
    bool matches (const posy::PresetValues&) const;

    /** Chooses a progression by its place in the list; -1 for none. It is kept in the saved state. */
    void setProgression (int index);
    int progression() const               { return chosenProgression.load (std::memory_order_relaxed); }
    /** Holds one chord of a progression from the window: the key it presses and
        what it adds to the chord. A playing progression stops. */
    void auditionChord (int note, unsigned extensions);
    void releaseAudition()                { audition.store (-1); }

    /** How large the window was last, as a multiple of its natural size. It is kept in the saved state. */
    void setEditorScale (float scale);
    float editorScale() const;

    /** Chooses the rhythm the progression is played in, by its place in the list. It is kept in the saved state. */
    void setRhythm (int index);
    int rhythm() const                    { return chosenRhythm.load (std::memory_order_relaxed); }
    /** Starts or stops the progression. While a host plays it joins at the host's own bar, or,
        with fromFirstChord, plays its first chord now and moves on at the host's bar lines. */
    void setProgressionPlaying (bool shouldPlay, bool fromFirstChord = false);
    bool isProgressionPlaying() const     { return progressionPlaying.load (std::memory_order_relaxed); }
    /** The bar of the progression being played, or -1. */
    int progressionStep() const           { return playingStep.load (std::memory_order_relaxed); }
    /** True while the progression is switched on but silent because the host's
        playback, which it had been following, has stopped. It starts again with the host. */
    bool isWaitingForHost() const         { return waitingForHost.load (std::memory_order_relaxed); }

    /** Writes the chosen progression, in the current key and voicing, to a MIDI
        file in `folder`, ready to be dragged into a DAW. Returns the file, or an
        invalid one if there is no progression or it could not be written. */
    juce::File writeProgressionMidi (const juce::File& folder) const;

    //==============================================================================
    // Mapping: pads, knobs and typing keys that work Posy's controls.

    /** Which control each mapped pad, knob and key works. Change it with setMapping and clearMapping. */
    const posy::MidiMap& mappings() const   { return midiMap; }
    /** Maps a control and saves the mappings. */
    void setMapping (int target, posy::MapSource);
    void clearMapping (int target);
    /** Reads the mappings again from their file. */
    void reloadMappings();

    /** While a control is being learnt, the next note or controller that arrives
        is kept for takeLearned instead of being played. -1 ends it. */
    void setLearnTarget (int target);
    posy::MapSource takeLearned();

    /** Presses or lets go of a mapped control, as its typing key does. */
    void triggerMapped (int target, bool down);
    /** Carries out what mapped pads and knobs asked for that has to wait for the
        message thread: settings, mostly. A timer calls this; tests call it themselves. */
    void applyMappedChanges();
    /** The chord of the progression held through a mapping, by its place, or -1. */
    int mappedStep() const                  { return mappedStepShown.load (std::memory_order_relaxed); }

    /** Moves to the next or the previous preset, through the built-in ones and then your own. */
    void stepPreset (int direction);
    juce::File presetFolder { posy::userPresetFolder() };   // where your own presets are kept

    juce::AudioProcessorValueTreeState apvts;
    juce::MidiKeyboardState keyboardState;   // keys from the on-screen keyboard and from the host
    posy::Performer performer;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    posy::PerformSettings readPerformSettings() const;
    float param (const char* id) const;
    void processDelay (juce::AudioBuffer<float>&, double bpm);

    void timerCallback() override   { applyMappedChanges(); }
    void saveMappings() const;
    void setPlain (const char* paramId, float plainValue);
    void handleMappedInput (juce::MidiBuffer&);
    bool handleMappedMessage (const juce::MidiMessage&, int time, juce::MidiBuffer& out);
    void pressMapped (int target, bool down, int velocity, int time, juce::MidiBuffer& out);
    void changeMapped (int target);

    /** A few numbers passed from one thread to one other without locking. */
    struct MapQueue
    {
        static constexpr unsigned size = 64;

        bool push (int value)
        {
            const unsigned end = written.load (std::memory_order_relaxed);
            if (end - read.load (std::memory_order_acquire) >= size)
                return false;

            items[end % size] = value;
            written.store (end + 1, std::memory_order_release);
            return true;
        }

        bool pop (int& value)
        {
            const unsigned start = read.load (std::memory_order_relaxed);
            if (start == written.load (std::memory_order_acquire))
                return false;

            value = items[start % size];
            read.store (start + 1, std::memory_order_release);
            return true;
        }

        bool isEmpty() const   { return read.load (std::memory_order_relaxed) == written.load (std::memory_order_relaxed); }

        std::array<int, size> items {};
        std::atomic<unsigned> read { 0 }, written { 0 };
    };

    posy::MidiMap midiMap;
    std::atomic<int> learnTarget { -1 }, learned { -1 };   // learned: kind << 8 | number
    MapQueue toAudio;      // presses from typing keys: target | down << 8
    MapQueue toMessage;    // settings a mapped pad asked to change: the target
    std::array<std::atomic<float>, posy::maptarget::numKnobs> knobWanted;   // where a mapped knob was turned to (0 to 1), or -1
    std::atomic<bool> keyLockWanted { false };   // something mapped played the key's chords, which needs key lock
    std::atomic<int> mappedStepShown { -1 };
    std::array<bool, posy::maptarget::count> mappedDown {};   // audio thread from here down
    std::array<int, posy::maptarget::numChords> mappedChordNote {};
    int mappedStepHeld = -1;
    juce::MidiBuffer mapScratch;

    std::atomic<int> chosenProgression { -1 }, playingStep { -1 }, chosenRhythm { 0 };
    std::atomic<bool> progressionPlaying { false }, waitingForHost { false };
    posy::ProgressionPlayer progressionPlayer;
    bool followedHost = false;
    std::atomic<int> startRequest { 0 };   // 1 = start at the host's bar, 2 = start on the first chord
    long long barOffset = 0;               // the host bar that plays the first chord (audio thread)

    // A chord held from the window, as note | extensions << 8, or -1: what is
    // wanted, and what the audio thread last acted on.
    std::atomic<int> audition { -1 };
    int auditioned = -1;   // audio thread: the progression was last played along with the host

    posy::SynthSettings synthSettings;
    juce::Synthesiser synth;
    juce::MidiBuffer chordMidi;

    juce::dsp::Chorus<float> chorus;
    juce::Reverb reverb;

    std::array<std::vector<float>, 2> delayBuffer;
    std::array<float, 2> delayDamp {};
    int delayWrite = 0;
    juce::SmoothedValue<float> delayMix, gain;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PosyProcessor)
};
