#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    constexpr int numVoices = 24;
    constexpr double arpStepBeats[] = { 1.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125 };

    juce::ParameterID pid (const char* id) { return { id, 1 }; }
}

PosyProcessor::PosyProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PosyState", createLayout())
{
    for (int i = 0; i < numVoices; ++i)
        synth.addVoice (new posy::PosyVoice (synthSettings));

    synth.addSound (new posy::PosySound());
    setLoadedPreset ("Init", false);
    posy::progressions();  // built here so the audio thread never has to
    posy::rhythms();

    for (auto& wanted : knobWanted)
        wanted.store (-1.0f);

    mapScratch.ensureSize (4096);
    reloadMappings();
    startTimerHz (50);
}

PosyProcessor::~PosyProcessor()
{
    stopTimer();
}

//==============================================================================
// Mapping. A mapped note or controller never reaches the chords: it works its
// control instead. Whatever makes a sound (a chord, the progression) is done
// here on the audio thread, on time; settings are handed to the message thread.
void PosyProcessor::reloadMappings()
{
    midiMap.clearAll();

    const auto file = posy::userMidiMapFile();
    if (! file.existsAsFile())
        return;

    const auto parsed = juce::JSON::parse (file);

    if (const auto* list = parsed["mappings"].getArray())
    {
        for (const auto& item : *list)
        {
            const int target = posy::mapTargetFromId (item["target"].toString().toStdString());
            const auto kind = item["source"].toString();

            if (kind == "note")
                midiMap.set (target, { posy::MapSource::note, (int) item["number"] });
            else if (kind == "cc")
                midiMap.set (target, { posy::MapSource::cc, (int) item["number"] });
            else if (kind == "key")
                midiMap.set (target, { posy::MapSource::key, posy::mapKeyCode (item["key"].toString().toStdString()) });
        }
    }
}

void PosyProcessor::saveMappings() const
{
    juce::Array<juce::var> list;

    for (int target = 0; target < posy::maptarget::count; ++target)
    {
        for (const auto source : { midiMap.midi (target), midiMap.key (target) })
        {
            if (source.kind == posy::MapSource::none)
                continue;

            auto* item = new juce::DynamicObject();
            item->setProperty ("target", juce::String (posy::mapTargetId (target)));

            if (source.kind == posy::MapSource::key)
            {
                item->setProperty ("source", "key");
                item->setProperty ("key", juce::String (posy::mapKeyName (source.number)));
            }
            else
            {
                item->setProperty ("source", source.kind == posy::MapSource::note ? "note" : "cc");
                item->setProperty ("number", source.number);
            }

            list.add (juce::var (item));
        }
    }

    auto* root = new juce::DynamicObject();
    root->setProperty ("version", 1);
    root->setProperty ("mappings", list);

    const auto file = posy::userMidiMapFile();
    if (file.getParentDirectory().createDirectory().wasOk())
        file.replaceWithText (juce::JSON::toString (juce::var (root)));
}

void PosyProcessor::setMapping (int target, posy::MapSource source)
{
    midiMap.set (target, source);
    saveMappings();
}

void PosyProcessor::clearMapping (int target)
{
    midiMap.clear (target);
    saveMappings();
}

void PosyProcessor::setLearnTarget (int target)
{
    learned.store (-1);
    learnTarget.store (target >= 0 && target < posy::maptarget::count ? target : -1);
}

posy::MapSource PosyProcessor::takeLearned()
{
    const int value = learned.exchange (-1);
    if (value < 0)
        return {};

    return { (value >> 8) == 1 ? posy::MapSource::note : posy::MapSource::cc, value & 0x7f };
}

void PosyProcessor::triggerMapped (int target, bool down)
{
    using namespace posy::maptarget;

    if (target < 0 || target >= count || isKnob (target))
        return;

    if (isPlayed (target))
        toAudio.push (target | (down ? 0x100 : 0));
    else if (down)
        changeMapped (target);
}

void PosyProcessor::setPlain (const char* paramId, float plainValue)
{
    if (auto* parameter = apvts.getParameter (paramId))
    {
        const float target = parameter->convertTo0to1 (plainValue);

        if (std::abs (target - parameter->getValue()) > 1.0e-6f)
        {
            parameter->beginChangeGesture();
            parameter->setValueNotifyingHost (target);
            parameter->endChangeGesture();
        }
    }
}

/** A mapped pad, mode button or preset arrow, pressed. Message thread. */
void PosyProcessor::changeMapped (int target)
{
    using namespace posy::maptarget;
    static const char* const extensionIds[] = { ids::ext6, ids::extMin7, ids::extMaj7, ids::ext9 };

    if (target >= firstPad && target < firstPad + 4)
    {
        // Like clicking the pad: the lit chord type again goes back to Auto.
        const int wanted = target - firstPad + 1;
        setPlain (ids::quality, juce::roundToInt (param (ids::quality)) == wanted ? 0.0f : (float) wanted);
    }
    else if (target >= firstPad + 4 && target < firstPad + numPads)
    {
        const char* id = extensionIds[target - firstPad - 4];
        setPlain (id, param (id) > 0.5f ? 0.0f : 1.0f);
    }
    else if (target >= firstMode && target < firstMode + numModes)
    {
        setPlain (ids::mode, (float) (target - firstMode));
    }
    else if (target == presetPrevious || target == presetNext)
    {
        stepPreset (target == presetNext ? 1 : -1);
    }
}

void PosyProcessor::applyMappedChanges()
{
    // Set before the request is cleared, so there is no moment with neither.
    if (keyLockWanted.load())
    {
        setPlain (ids::keyLock, 1.0f);
        keyLockWanted.store (false);
    }

    for (int target = 0; toMessage.pop (target);)
        changeMapped (target);

    for (int i = 0; i < posy::maptarget::numKnobs; ++i)
    {
        if (const float wanted = knobWanted[(size_t) i].exchange (-1.0f); wanted >= 0.0f)
        {
            if (auto* parameter = apvts.getParameter (posy::mapKnobIds[i]))
            {
                if (std::abs (wanted - parameter->getValue()) > 1.0e-6f)
                {
                    parameter->beginChangeGesture();
                    parameter->setValueNotifyingHost (wanted);
                    parameter->endChangeGesture();
                }
            }
        }
    }
}

void PosyProcessor::stepPreset (int direction)
{
    const auto& factory = posy::factoryPresets();
    const auto user = posy::loadPresetFolder (presetFolder);
    const int total = (int) (factory.size() + user.size());
    if (total == 0)
        return;

    // With no preset loaded, or one that has gone, it starts from the first.
    const auto name = loadedPresetName();
    const bool wasUser = loadedPresetIsUser();
    const auto& list = wasUser ? user : factory;
    const auto found = std::find_if (list.begin(), list.end(), [&] (const posy::Preset& p) { return p.name == name; });
    int next = 0;

    if (found != list.end())
        next = ((wasUser ? (int) factory.size() : 0) + (int) (found - list.begin()) + direction + total) % total;

    const bool isUser = next >= (int) factory.size();
    applyPreset (isUser ? user[(size_t) next - factory.size()] : factory[(size_t) next], isUser);
}

/** Takes mapped notes and controllers out of what came in, and acts on them. Audio thread. */
void PosyProcessor::handleMappedInput (juce::MidiBuffer& midi)
{
    if (! midiMap.hasMidi() && learnTarget.load (std::memory_order_relaxed) < 0 && toAudio.isEmpty())
        return;

    mapScratch.clear();

    for (int press = 0; toAudio.pop (press);)
        pressMapped (press & 0xff, (press & 0x100) != 0, 96, 0, mapScratch);

    for (const auto meta : midi)
        if (! handleMappedMessage (meta.getMessage(), meta.samplePosition, mapScratch))
            mapScratch.addEvent (meta.data, meta.numBytes, meta.samplePosition);

    midi.swapWith (mapScratch);
}

/** True if the message was a mapped one, or one being learnt, and so is used up. */
bool PosyProcessor::handleMappedMessage (const juce::MidiMessage& message, int time, juce::MidiBuffer& out)
{
    const int learning = learnTarget.load (std::memory_order_relaxed);

    if (message.isNoteOn())
    {
        const int note = message.getNoteNumber();

        if (learning >= 0)
        {
            if (! posy::maptarget::isKnob (learning))
                learned.store (0x100 | note, std::memory_order_relaxed);
            return true;
        }

        const int target = midiMap.targetForNote (note);
        if (target < 0)
            return false;

        pressMapped (target, true, message.getVelocity(), time, out);
        return true;
    }

    if (message.isNoteOff())
    {
        const int target = midiMap.targetForNote (message.getNoteNumber());
        if (target < 0)
            return false;

        pressMapped (target, false, 0, time, out);
        return true;
    }

    if (message.isController() && posy::isMappableController (message.getControllerNumber()))
    {
        const int number = message.getControllerNumber();
        const int value = message.getControllerValue();

        if (learning >= 0)
        {
            learned.store (0x200 | number, std::memory_order_relaxed);
            return true;
        }

        const int target = midiMap.targetForController (number);
        if (target < 0)
            return false;

        // A controller turns a knob, or works a button: down in its top half, up in its bottom half.
        if (posy::maptarget::isKnob (target))
            knobWanted[(size_t) (target - posy::maptarget::firstKnob)].store ((float) value / 127.0f, std::memory_order_relaxed);
        else
            pressMapped (target, value >= 64, 96, time, out);

        return true;
    }

    return false;
}

/** A mapped control pressed or let go. Audio thread. */
void PosyProcessor::pressMapped (int target, bool down, int velocity, int time, juce::MidiBuffer& out)
{
    using namespace posy::maptarget;

    if (target < 0 || target >= count || isKnob (target) || mappedDown[(size_t) target] == down)
        return;

    mappedDown[(size_t) target] = down;
    const int chosen = chosenProgression.load (std::memory_order_relaxed);
    const int keyRoot = juce::roundToInt (param (ids::keyRoot));
    const auto scale = (posy::Scale) juce::roundToInt (param (ids::scale));

    if (target == play)
    {
        if (down && chosen >= 0)
        {
            const bool shouldPlay = ! progressionPlaying.load (std::memory_order_relaxed);
            if (shouldPlay)
                keyLockWanted.store (true, std::memory_order_relaxed);   // a progression is its key's own chords
            setProgressionPlaying (shouldPlay);
        }
    }
    else if (target == hold)
    {
        if (down && chosen >= 0)
            keyLockWanted.store (true, std::memory_order_relaxed);
        setProgressionPlaying (down, true);
    }
    else if (isStep (target))
    {
        const int index = target - firstStep;

        if (down)
        {
            const auto& all = posy::progressions();
            posy::ProgressionStep steps[posy::Progression::maxSteps];
            const int stepCount = chosen >= 0 && chosen < (int) all.size() ? posy::progressionSteps (all[(size_t) chosen], keyRoot, scale, steps) : 0;

            if (index < stepCount)
            {
                keyLockWanted.store (true, std::memory_order_relaxed);
                auditionChord (steps[index].note, steps[index].extensions);
                mappedStepHeld = index;
                mappedStepShown.store (index, std::memory_order_relaxed);
            }
        }
        else if (mappedStepHeld == index)
        {
            // Only the chord pressed last is let go; an earlier one was already replaced.
            releaseAudition();
            mappedStepHeld = -1;
            mappedStepShown.store (-1, std::memory_order_relaxed);
        }
    }
    else if (isChord (target))
    {
        const int index = target - firstChord;

        if (down)
        {
            const int note = posy::chordsInKey (keyRoot, scale)[(size_t) index].note;
            keyLockWanted.store (true, std::memory_order_relaxed);
            mappedChordNote[(size_t) index] = note;
            out.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) juce::jlimit (1, 127, velocity)), time);
        }
        else
        {
            out.addEvent (juce::MidiMessage::noteOff (1, mappedChordNote[(size_t) index]), time);
        }
    }
    else if (down)
    {
        toMessage.push (target);
    }
}

//==============================================================================
void PosyProcessor::setProgression (int index)
{
    const auto& all = posy::progressions();
    index = index >= 0 && index < (int) all.size() ? index : -1;

    chosenProgression.store (index);
    apvts.state.setProperty ("progression", index >= 0 ? juce::String (all[(size_t) index].id) : juce::String(), nullptr);

    if (index < 0)
        progressionPlaying.store (false);
}

void PosyProcessor::auditionChord (int note, unsigned extensions)
{
    setProgressionPlaying (false);
    audition.store (juce::jlimit (0, 127, note) | (int) ((extensions & 0xfu) << 8));
}

void PosyProcessor::setEditorScale (float scale)
{
    apvts.state.setProperty ("windowScale", juce::jlimit (0.6f, 2.0f, scale), nullptr);
}

float PosyProcessor::editorScale() const
{
    return juce::jlimit (0.6f, 2.0f, (float) apvts.state.getProperty ("windowScale", 1.0f));
}

void PosyProcessor::setRhythm (int index)
{
    const auto& all = posy::rhythms();
    index = index >= 0 && index < (int) all.size() ? index : 0;

    chosenRhythm.store (index);
    apvts.state.setProperty ("rhythm", juce::String (all[(size_t) index].id), nullptr);
}

void PosyProcessor::setProgressionPlaying (bool shouldPlay, bool fromFirstChord)
{
    // Switching it on by hand always plays: along with the host if that is
    // running, or freely as a preview if it is not.
    waitingForHost.store (false);
    const bool willPlay = shouldPlay && chosenProgression.load() >= 0;

    // Asked of one that is already playing, it carries on from where it is.
    if (willPlay && ! progressionPlaying.load())
        startRequest.store (fromFirstChord ? 2 : 1);

    progressionPlaying.store (willPlay);
}

//==============================================================================
// The loaded preset is kept in the saved state, so a project reopens showing it.
void PosyProcessor::setLoadedPreset (const juce::String& name, bool isUserPreset)
{
    apvts.state.setProperty ("presetName", name, nullptr);
    apvts.state.setProperty ("presetIsUser", isUserPreset, nullptr);
}

juce::String PosyProcessor::loadedPresetName() const
{
    return apvts.state.getProperty ("presetName").toString();
}

bool PosyProcessor::loadedPresetIsUser() const
{
    return (bool) apvts.state.getProperty ("presetIsUser");
}

void PosyProcessor::applyPreset (const posy::Preset& preset, bool isUserPreset)
{
    for (const auto& [id, value] : preset.values)
    {
        if (auto* parameter = apvts.getParameter (id))
        {
            const float target = parameter->convertTo0to1 (value);

            if (std::abs (target - parameter->getValue()) > 1.0e-6f)
            {
                parameter->beginChangeGesture();
                parameter->setValueNotifyingHost (target);
                parameter->endChangeGesture();
            }
        }
    }

    setLoadedPreset (preset.name, isUserPreset);
}

posy::PresetValues PosyProcessor::currentValues() const
{
    auto values = posy::defaultPresetValues();

    for (auto& [id, value] : values)
        if (auto* parameter = apvts.getParameter (id))
            value = parameter->convertFrom0to1 (parameter->getValue());

    return values;
}

bool PosyProcessor::matches (const posy::PresetValues& values) const
{
    for (const auto& [id, value] : values)
        if (auto* parameter = apvts.getParameter (id))
            if (std::abs (parameter->convertTo0to1 (value) - parameter->getValue()) > 1.0e-4f)
                return false;

    return true;
}

juce::AudioProcessorValueTreeState::ParameterLayout PosyProcessor::createLayout()
{
    using Choice = juce::AudioParameterChoice;
    using Bool = juce::AudioParameterBool;
    using Float = juce::AudioParameterFloat;
    using Range = juce::NormalisableRange<float>;

    juce::StringArray sounds;
    for (const auto& preset : posy::soundPresets)
        sounds.add (preset.name);

    const auto percent = juce::AudioParameterFloatAttributes().withStringFromValueFunction (
        [] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; });
    const auto trim = juce::AudioParameterFloatAttributes().withStringFromValueFunction (
        [] (float v, int) { return (v > 0.0f ? "+" : "") + juce::String (juce::roundToInt (v * 100.0f)); });

    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<Choice> (pid (ids::sound), "Sound", sounds, 0));

    layout.add (std::make_unique<Choice> (pid (ids::quality), "Chord Type",
                                          juce::StringArray { "Auto", "Major", "Minor", "Sus", "Dim" }, 0));
    layout.add (std::make_unique<Bool> (pid (ids::ext6), "Add 6", false));
    layout.add (std::make_unique<Bool> (pid (ids::extMin7), "Add m7", false));
    layout.add (std::make_unique<Bool> (pid (ids::extMaj7), "Add M7", false));
    layout.add (std::make_unique<Bool> (pid (ids::ext9), "Add 9", false));

    layout.add (std::make_unique<Float> (pid (ids::voicing), "Voicing", Range (0.0f, 1.0f), 0.5f, percent));
    layout.add (std::make_unique<Choice> (pid (ids::voicingMode), "Voicing Mode",
                                          juce::StringArray { "Voice-lead", "Follow key" }, 0));
    layout.add (std::make_unique<Choice> (pid (ids::spread), "Spread",
                                          juce::StringArray { "Close", "Open", "Wide" }, 0));
    layout.add (std::make_unique<Bool> (pid (ids::bass), "Bass Note", true));

    layout.add (std::make_unique<Bool> (pid (ids::keyLock), "Key Lock", false));
    layout.add (std::make_unique<Choice> (pid (ids::keyRoot), "Key",
                                          juce::StringArray { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" }, 0));
    layout.add (std::make_unique<Choice> (pid (ids::scale), "Scale",
                                          juce::StringArray { "Major", "Minor", "Dorian", "Mixolydian", "Lydian", "Phrygian", "Harmonic minor" }, 0));

    layout.add (std::make_unique<Choice> (pid (ids::mode), "Play Mode",
                                          juce::StringArray { "Chord", "Strum", "Arp" }, 0));
    layout.add (std::make_unique<Float> (pid (ids::strum), "Strum Time", Range (5.0f, 150.0f, 1.0f), 35.0f,
                                         juce::AudioParameterFloatAttributes().withLabel ("ms")));
    layout.add (std::make_unique<Choice> (pid (ids::arpPattern), "Arp Pattern",
                                          juce::StringArray { "Up", "Down", "Up-down", "Random" }, 0));
    layout.add (std::make_unique<Choice> (pid (ids::arpRate), "Arp Rate",
                                          juce::StringArray { "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32" }, 3));
    layout.add (std::make_unique<Choice> (pid (ids::arpOctaves), "Arp Octaves",
                                          juce::StringArray { "1 oct", "2 oct", "3 oct" }, 0));
    layout.add (std::make_unique<Bool> (pid (ids::keyswitches), "Keyswitches", true));

    layout.add (std::make_unique<Float> (pid (ids::tone), "Tone", Range (-1.0f, 1.0f), 0.0f, trim));
    layout.add (std::make_unique<Float> (pid (ids::attack), "Attack", Range (-1.0f, 1.0f), 0.0f, trim));
    layout.add (std::make_unique<Float> (pid (ids::release), "Release", Range (-1.0f, 1.0f), 0.0f, trim));
    layout.add (std::make_unique<Float> (pid (ids::chorus), "Chorus", Range (0.0f, 1.0f), 0.25f, percent));
    layout.add (std::make_unique<Float> (pid (ids::delay), "Delay", Range (0.0f, 1.0f), 0.0f, percent));
    layout.add (std::make_unique<Float> (pid (ids::reverb), "Reverb", Range (0.0f, 1.0f), 0.3f, percent));
    layout.add (std::make_unique<Float> (pid (ids::volume), "Volume", Range (-36.0f, 6.0f, 0.1f), -6.0f,
                                         juce::AudioParameterFloatAttributes().withLabel ("dB")));

    return layout;
}

float PosyProcessor::param (const char* id) const
{
    return apvts.getRawParameterValue (id)->load (std::memory_order_relaxed);
}

juce::File PosyProcessor::writeProgressionMidi (const juce::File& folder) const
{
    const int chosen = progression();
    const auto& all = posy::progressions();
    if (chosen < 0 || chosen >= (int) all.size())
        return {};

    const auto spec = readPerformSettings().spec;
    const auto& pattern = posy::rhythms()[(size_t) juce::jlimit (0, (int) posy::rhythms().size() - 1, rhythm())];
    const auto name = posy::progressionClipName (all[(size_t) chosen], spec.keyRoot, spec.scale, &pattern);
    const auto bytes = posy::midiFileBytes (posy::progressionClip (all[(size_t) chosen], spec, &pattern), name);

    // The DAW names the clip after the file.
    const auto file = folder.getChildFile (juce::File::createLegalFileName (juce::String (name) + ".mid"));

    if (! folder.createDirectory().wasOk() || ! file.replaceWithData (bytes.data(), bytes.size()))
        return {};

    return file;
}

posy::PerformSettings PosyProcessor::readPerformSettings() const
{
    const auto index = [this] (const char* id) { return juce::roundToInt (param (id)); };
    const auto isOn = [this] (const char* id) { return param (id) > 0.5f; };

    posy::PerformSettings s;
    s.spec.quality = (posy::Quality) index (ids::quality);
    s.spec.extensions = (isOn (ids::ext6) ? posy::ext6 : 0u)
                      | (isOn (ids::extMin7) ? posy::extMin7 : 0u)
                      | (isOn (ids::extMaj7) ? posy::extMaj7 : 0u)
                      | (isOn (ids::ext9) ? posy::ext9 : 0u);
    s.spec.keyLock = isOn (ids::keyLock) || keyLockWanted.load (std::memory_order_relaxed);
    s.spec.keyRoot = index (ids::keyRoot);
    s.spec.scale = (posy::Scale) index (ids::scale);
    s.spec.voicingMode = (posy::VoicingMode) index (ids::voicingMode);
    s.spec.voicing = param (ids::voicing);
    s.spec.spread = (posy::Spread) index (ids::spread);
    s.spec.bass = isOn (ids::bass);

    s.mode = (posy::PerformMode) index (ids::mode);
    s.strumMs = param (ids::strum);
    s.arpPattern = (posy::ArpPattern) index (ids::arpPattern);
    s.arpStepBeats = arpStepBeats[juce::jlimit (0, 5, index (ids::arpRate))];
    s.arpOctaves = index (ids::arpOctaves) + 1;
    s.keyswitches = isOn (ids::keyswitches);
    return s;
}

bool PosyProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void PosyProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    synth.setCurrentPlaybackSampleRate (sampleRate);
    performer.reset();
    keyboardState.reset();

    const juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) juce::jmax (1, samplesPerBlock),
                                        (juce::uint32) juce::jmax (1, getTotalNumOutputChannels()) };
    chorus.prepare (spec);
    chorus.setRate (0.5f);
    chorus.setDepth (0.2f);
    chorus.setCentreDelay (9.0f);
    chorus.setFeedback (0.0f);
    chorus.reset();

    reverb.setSampleRate (sampleRate);
    reverb.reset();

    for (auto& channel : delayBuffer)
        channel.assign ((size_t) (sampleRate * 2.0) + 1, 0.0f);
    delayDamp.fill (0.0f);
    delayWrite = 0;

    delayMix.reset (sampleRate, 0.05);
    delayMix.setCurrentAndTargetValue (param (ids::delay));
    gain.reset (sampleRate, 0.05);
    gain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (param (ids::volume)));
}

void PosyProcessor::processDelay (juce::AudioBuffer<float>& buffer, double bpm)
{
    const int numSamples = buffer.getNumSamples();
    const int numChannels = juce::jmin (2, buffer.getNumChannels());
    const int size = (int) delayBuffer[0].size();

    delayMix.setTargetValue (param (ids::delay));

    if (size < 2 || (! delayMix.isSmoothing() && delayMix.getTargetValue() <= 0.0f))
    {
        // Delay is off: keep the lines empty so no stale echo comes back later.
        if (size >= 2 && (delayDamp[0] != 0.0f || delayDamp[1] != 0.0f))
        {
            for (auto& channel : delayBuffer)
                std::fill (channel.begin(), channel.end(), 0.0f);
            delayDamp.fill (0.0f);
        }
        return;
    }

    // Dotted eighth on the left, quarter note on the right.
    const double beat = 60.0 / bpm * getSampleRate();
    const std::array<int, 2> time { juce::jlimit (1, size - 1, (int) (beat * 0.75)),
                                    juce::jlimit (1, size - 1, (int) beat) };
    constexpr float feedback = 0.38f;

    for (int i = 0; i < numSamples; ++i)
    {
        const float mix = delayMix.getNextValue();

        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto& line = delayBuffer[(size_t) ch];
            float* data = buffer.getWritePointer (ch);

            const float echo = line[(size_t) ((delayWrite - time[(size_t) ch] + size) % size)];
            delayDamp[(size_t) ch] += 0.35f * (echo - delayDamp[(size_t) ch]);
            line[(size_t) delayWrite] = data[i] + delayDamp[(size_t) ch] * feedback;
            data[i] += echo * mix * 0.6f;
        }

        delayWrite = (delayWrite + 1) % size;
    }
}

void PosyProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    buffer.clear();

    // Mapped pads and knobs work their controls and go no further.
    handleMappedInput (midi);

    // The host's tempo and, while it plays, where it is in its timeline.
    double bpm = 120.0, beatsPerBar = 4.0;
    bool hostPlaying = false, haveHostBeats = false, haveHostBarStart = false;
    double hostBeats = 0.0, hostBarStart = 0.0;

    if (auto* hostPlayHead = getPlayHead())
    {
        if (const auto position = hostPlayHead->getPosition())
        {
            if (const auto hostBpm = position->getBpm())
                bpm = juce::jlimit (20.0, 400.0, *hostBpm);

            hostPlaying = position->getIsPlaying();

            if (const auto beats = position->getPpqPosition())
            {
                hostBeats = *beats;
                haveHostBeats = true;
            }

            if (const auto barStart = position->getPpqPositionOfLastBarStart())
            {
                hostBarStart = *barStart;
                haveHostBarStart = true;
            }

            if (const auto signature = position->getTimeSignature())
                if (signature->numerator > 0 && signature->denominator > 0)
                    beatsPerBar = signature->numerator * 4.0 / signature->denominator;
        }
    }

    // A playing progression presses one key of the current key per bar, and says
    // what that bar adds to its chord (a seventh, a ninth).
    posy::Performer::ExtensionChange extensionChanges[posy::ProgressionPlayer::maxEvents + 4];
    int numExtensionChanges = 0;
    {
        // A chord held from the window stops the progression, in this same block.
        const int wantedAudition = audition.load (std::memory_order_relaxed);

        posy::ProgressionStep steps[posy::Progression::maxSteps];
        int numSteps = 0;
        const int chosen = chosenProgression.load (std::memory_order_relaxed);
        const auto& all = posy::progressions();

        if (wantedAudition < 0 && progressionPlaying.load (std::memory_order_relaxed) && chosen >= 0 && chosen < (int) all.size())
            numSteps = posy::progressionSteps (all[(size_t) chosen], juce::roundToInt (param (ids::keyRoot)),
                                               (posy::Scale) juce::roundToInt (param (ids::scale)), steps);

        // While the host plays, the progression follows its bar lines. When the
        // host stops, the progression goes quiet until the host plays again. If
        // the host was not playing to begin with, it runs freely as a preview.
        const bool follow = numSteps > 0 && hostPlaying && haveHostBeats;

        if (numSteps == 0)
        {
            followedHost = false;
            waitingForHost.store (false, std::memory_order_relaxed);
        }
        else if (follow)
        {
            followedHost = true;
            waitingForHost.store (false, std::memory_order_relaxed);
        }
        else if (followedHost)
        {
            followedHost = false;
            waitingForHost.store (true, std::memory_order_relaxed);
        }

        if (waitingForHost.load (std::memory_order_relaxed))
            numSteps = 0;

        posy::ProgressionPlayer::Event events[posy::ProgressionPlayer::maxEvents];
        int numEvents = 0;
        const bool wasPlaying = progressionPlayer.step() >= 0;
        const auto& allRhythms = posy::rhythms();
        const auto* pattern = &allRhythms[(size_t) juce::jlimit (0, (int) allRhythms.size() - 1, chosenRhythm.load (std::memory_order_relaxed))];

        // Where a progression that has just been switched on starts.
        const int startRequested = numSteps > 0 ? startRequest.exchange (0, std::memory_order_relaxed) : 0;

        if (follow)
        {
            // Prefer the host's own word on where the bar began; it copes with changes of time signature.
            const bool useBarStart = haveHostBarStart && hostBeats - hostBarStart > -1.0e-9 && hostBeats - hostBarStart < beatsPerBar + 1.0e-6;
            const auto bar = useBarStart ? std::llround (hostBarStart / beatsPerBar) : (long long) std::floor (hostBeats / beatsPerBar);
            const double intoBar = useBarStart ? hostBeats - hostBarStart : hostBeats - (double) bar * beatsPerBar;

            // HOLD plays the first chord in the bar it was pressed in; Play joins at the host's own bar.
            if (startRequested != 0)
                barOffset = startRequested == 2 ? (long long) bar : 0;

            numEvents = progressionPlayer.processSynced (steps, numSteps, numSamples, getSampleRate(), bpm, (long long) bar - barOffset, intoBar, beatsPerBar, events, pattern);
        }
        else
        {
            if (startRequested != 0)
                barOffset = 0;

            numEvents = progressionPlayer.process (steps, numSteps, numSamples, getSampleRate(), bpm, events, pattern);
        }

        for (int i = 0; i < numEvents; ++i)
        {
            const int time = juce::jlimit (0, juce::jmax (0, numSamples - 1), events[i].time);

            if (events[i].down)
            {
                extensionChanges[numExtensionChanges++] = { time, events[i].extensions };
                midi.addEvent (juce::MidiMessage::noteOn (posy::Performer::ownChannel, events[i].note, (juce::uint8) 96), time);
            }
            else
            {
                midi.addEvent (juce::MidiMessage::noteOff (posy::Performer::ownChannel, events[i].note), time);
            }
        }

        // Once it stops, keys played by hand are plain again.
        // (A rhythm can be between hits when it stops, with no key to let go.)
        if (wasPlaying && progressionPlayer.step() < 0)
            extensionChanges[numExtensionChanges++] = { 0, 0u };

        playingStep.store (progressionPlayer.step(), std::memory_order_relaxed);

        // The held chord's key goes down after anything the progression let go of.
        if (wantedAudition != auditioned)
        {
            if (auditioned >= 0)
            {
                midi.addEvent (juce::MidiMessage::noteOff (posy::Performer::ownChannel, auditioned & 0x7f), 0);

                if (wantedAudition < 0 && progressionPlayer.step() < 0)
                    extensionChanges[numExtensionChanges++] = { 0, 0u };
            }

            if (wantedAudition >= 0)
            {
                extensionChanges[numExtensionChanges++] = { 0, (unsigned) (wantedAudition >> 8) };
                midi.addEvent (juce::MidiMessage::noteOn (posy::Performer::ownChannel, wantedAudition & 0x7f, (juce::uint8) 96), 0);
            }

            auditioned = wantedAudition;
        }
    }

    // Merge in keys clicked on the on-screen keyboard.
    keyboardState.processNextMidiBuffer (midi, 0, numSamples, true);

    // Keys in, chord notes out.
    chordMidi.clear();
    performer.process (midi, chordMidi, numSamples, getSampleRate(), bpm, readPerformSettings(),
                       extensionChanges, numExtensionChanges);

    synthSettings.sound = juce::roundToInt (param (ids::sound));
    synthSettings.tone = param (ids::tone);
    synthSettings.attackTrim = param (ids::attack);
    synthSettings.releaseTrim = param (ids::release);
    synth.renderNextBlock (buffer, chordMidi, 0, numSamples);

    chorus.setMix (param (ids::chorus) * 0.6f);
    juce::dsp::AudioBlock<float> block (buffer);
    chorus.process (juce::dsp::ProcessContextReplacing<float> (block));

    processDelay (buffer, bpm);

    const float reverbAmount = param (ids::reverb);
    juce::Reverb::Parameters reverbParams;
    reverbParams.roomSize = 0.72f;
    reverbParams.damping = 0.45f;
    reverbParams.width = 1.0f;
    reverbParams.wetLevel = 0.3f * reverbAmount;
    reverbParams.dryLevel = 0.5f * (1.0f - 0.25f * reverbAmount);
    reverb.setParameters (reverbParams);

    if (buffer.getNumChannels() >= 2)
        reverb.processStereo (buffer.getWritePointer (0), buffer.getWritePointer (1), numSamples);
    else if (buffer.getNumChannels() == 1)
        reverb.processMono (buffer.getWritePointer (0), numSamples);

    // Output level, then a soft clip so big chords can't run away.
    gain.setTargetValue (juce::Decibels::decibelsToGain (param (ids::volume)));

    for (int i = 0; i < numSamples; ++i)
    {
        const float g = gain.getNextValue();
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        {
            float* data = buffer.getWritePointer (ch);
            data[i] = std::tanh (data[i] * g);
        }
    }

    // The generated chord notes also leave the plugin as MIDI, to drive other instruments.
    midi.swapWith (chordMidi);
}

juce::AudioProcessorEditor* PosyProcessor::createEditor()
{
    return new PosyEditor (*this);
}

void PosyProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (const auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void PosyProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (const auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            setProgression (posy::progressionIndex (apvts.state.getProperty ("progression").toString().toStdString()));
            setRhythm (posy::rhythmIndex (apvts.state.getProperty ("rhythm").toString().toStdString()));
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PosyProcessor();
}
