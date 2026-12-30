#include "Performer.h"

#include <algorithm>
#include <cmath>

namespace posy
{

namespace
{
    constexpr int midiChannel = 1;

    bool sameSpec (const ChordSpec& a, const ChordSpec& b)
    {
        return a.quality == b.quality && a.extensions == b.extensions
            && a.keyLock == b.keyLock && a.keyRoot == b.keyRoot && a.scale == b.scale
            && a.voicingMode == b.voicingMode && a.spread == b.spread && a.bass == b.bass
            && std::abs (a.voicing - b.voicing) < 1.0e-4f;
    }

    bool sameSettings (const PerformSettings& a, const PerformSettings& b)
    {
        return sameSpec (a.spec, b.spec) && a.mode == b.mode && a.arpPattern == b.arpPattern
            && a.arpOctaves == b.arpOctaves && a.keyswitches == b.keyswitches
            && std::abs (a.strumMs - b.strumMs) < 1.0e-3f
            && std::abs (a.arpStepBeats - b.arpStepBeats) < 1.0e-9;
    }
}

int Performer::keyswitchIndex (int note)
{
    for (int i = 0; i < numKeyswitches; ++i)
        if (keyswitchNotes[(size_t) i] == note)
            return i;
    return -1;
}

void Performer::reset()
{
    numRoots = 0;
    keyswitchMask = 0;
    progressionExtensions = 0;
    numQualityHeld = 0;
    chord = Chord {};
    on.fill (false);
    sustained.fill (false);
    numPending = 0;
    numArpNotes = 0;
    arpRunning = false;
    arpNote = -1;
    arpCounter = 0;
    arpLastIndex = -1;
    publish();
}

void Performer::process (const juce::MidiBuffer& in, juce::MidiBuffer& out, int numSamples,
                         double newSampleRate, double bpm, const PerformSettings& newSettings,
                         const ExtensionChange* changes, int numChanges)
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 44100.0;
    const double tempo = bpm > 1.0 ? bpm : 120.0;
    stepSamples = std::max (1.0, 60.0 / tempo * newSettings.arpStepBeats * sampleRate);

    if (! haveSettings)
    {
        settings = newSettings;
        haveSettings = true;
    }
    else if (! sameSettings (settings, newSettings))
    {
        const bool keyswitchesChanged = newSettings.keyswitches != settings.keyswitches;
        const bool restart = keyswitchesChanged || newSettings.mode != settings.mode;
        settings = newSettings;

        if (restart)
        {
            stopEverything (out, 0);

            if (keyswitchesChanged)
            {
                // Keys change meaning when the keyswitch zone turns on or off, so
                // forget what was held rather than risk a stuck chord.
                numRoots = 0;
                keyswitchMask = 0;
                numQualityHeld = 0;
            }
        }

        refresh (out, 0, restart);
    }

    int position = 0;
    int nextChange = 0;

    // The next key press picks these up; a chord that is already held is left as it is.
    const auto applyChanges = [&] (int upTo)
    {
        while (nextChange < numChanges && changes[nextChange].time <= upTo)
            progressionExtensions = changes[nextChange++].extensions;
    };

    for (const auto metadata : in)
    {
        const int time = juce::jlimit (0, juce::jmax (0, numSamples - 1), metadata.samplePosition);
        applyChanges (time);
        advance (out, position, time);
        position = juce::jmax (position, time);
        handleMessage (metadata.getMessage(), out, position);
    }

    applyChanges (numSamples);
    advance (out, position, numSamples);
    publish();
}

void Performer::handleMessage (const juce::MidiMessage& m, juce::MidiBuffer& out, int time)
{
    if (m.isNoteOn() || m.isNoteOff())
    {
        const int note = m.getNoteNumber();
        const bool down = m.isNoteOn();

        if (settings.keyswitches && note >= keyswitchLow && note <= keyswitchHigh)
        {
            const int index = keyswitchIndex (note);
            if (index < 0)
                return;

            if (index < 4)
            {
                // Keep the held quality keys in press order: the newest one wins.
                int kept = 0;
                for (int i = 0; i < numQualityHeld; ++i)
                    if (qualityStack[(size_t) i] != index)
                        qualityStack[(size_t) kept++] = qualityStack[(size_t) i];
                numQualityHeld = kept;

                if (down)
                    qualityStack[(size_t) numQualityHeld++] = index;
            }

            if (down)
                keyswitchMask |= (1u << index);
            else
                keyswitchMask &= ~(1u << index);

            refresh (out, time, false);
            return;
        }

        // A key can be held by hand and by the plugin at once. It stays down until both let go.
        const unsigned holder = m.getChannel() == ownChannel ? 2u : 1u;
        unsigned holders = 0;
        int kept = 0;
        for (int i = 0; i < numRoots; ++i)
        {
            if (roots[(size_t) i].note != note)
                roots[(size_t) kept++] = roots[(size_t) i];
            else if (down)
                holders = roots[(size_t) i].holders;                       // pressed again: it moves to the top
            else if ((roots[(size_t) i].holders & ~holder) != 0)
            {
                roots[(size_t) kept] = roots[(size_t) i];                  // still held the other way
                roots[(size_t) kept++].holders &= ~holder;
            }
        }
        numRoots = kept;

        if (down)
        {
            if (numRoots == (int) roots.size())
            {
                std::copy (roots.begin() + 1, roots.end(), roots.begin());
                --numRoots;
            }

            roots[(size_t) numRoots++] = { note, juce::jlimit (1, 127, (int) m.getVelocity()), holders | holder };
        }

        refresh (out, time, down);
        return;
    }

    if (m.isAllNotesOff() || m.isAllSoundOff())
    {
        numRoots = 0;
        keyswitchMask = 0;
        numQualityHeld = 0;
        stopEverything (out, time);
        chord = Chord {};
    }

    // Controllers, pitch bend, sustain pedal and so on go straight through.
    out.addEvent (m, time);
}

void Performer::advance (juce::MidiBuffer& out, int from, int to)
{
    const int n = to - from;
    if (n <= 0)
        return;

    // Strummed notes that are due in this stretch.
    int kept = 0;
    for (int i = 0; i < numPending; ++i)
    {
        auto p = pending[(size_t) i];

        if (p.delay < n)
        {
            noteOn (out, p.note, p.velocity, from + p.delay);
            sustained[(size_t) p.note] = true;
        }
        else
        {
            p.delay -= n;
            pending[(size_t) kept++] = p;
        }
    }
    numPending = kept;

    if (! arpRunning)
        return;

    double remaining = n;
    double offset = 0.0;

    for (;;)
    {
        const double next = arpNote >= 0 ? std::min (arpGate, arpToNext) : arpToNext;

        if (next >= remaining)
        {
            arpGate -= remaining;
            arpToNext -= remaining;
            break;
        }

        const double step = std::max (0.0, next);
        offset += step;
        remaining -= step;
        arpGate -= step;
        arpToNext -= step;

        const int time = std::min (to - 1, from + (int) offset);

        if (arpNote >= 0 && arpGate <= 1.0e-6)
        {
            if (! sustained[(size_t) arpNote])
                noteOff (out, arpNote, time);
            arpNote = -1;
        }

        if (arpToNext <= 1.0e-6)
        {
            arpStep (out, time);
            arpToNext += stepSamples;
        }
    }
}

void Performer::refresh (juce::MidiBuffer& out, int time, bool retrigger)
{
    if (numRoots > 0)
    {
        const auto& root = roots[(size_t) (numRoots - 1)];
        ChordSpec spec = settings.spec;
        spec.root = root.note;
        spec.quality = effectiveQuality();
        spec.extensions = effectiveExtensions();
        chord = buildChord (spec);
        velocity = root.velocity;
    }
    else
    {
        chord = Chord {};
    }

    // In arp mode only the bass note is held; the rest of the chord is arpeggiated.
    std::array<bool, 128> target {};
    for (int i = 0; i < chord.numNotes; ++i)
    {
        const int note = chord.notes[(size_t) i];
        if (settings.mode != PerformMode::Arp || note == chord.bassNote)
            target[(size_t) note] = true;
    }

    for (int note = 0; note < 128; ++note)
    {
        if (sustained[(size_t) note] && ! target[(size_t) note])
        {
            sustained[(size_t) note] = false;
            noteOff (out, note, time);
        }
    }

    if (settings.mode == PerformMode::Strum && retrigger)
    {
        numPending = 0;
        const int gap = std::max (1, (int) (settings.strumMs * 0.001 * sampleRate));

        for (int i = 0; i < chord.numNotes; ++i)
        {
            const int note = chord.notes[(size_t) i];

            if (i == 0)
            {
                noteOn (out, note, velocity, time);
                sustained[(size_t) note] = true;
            }
            else
            {
                pending[(size_t) numPending++] = { note, velocity, i * gap };
            }
        }
    }
    else
    {
        // Forget strummed notes that are no longer part of the chord.
        int kept = 0;
        for (int i = 0; i < numPending; ++i)
            if (target[(size_t) pending[(size_t) i].note])
                pending[(size_t) kept++] = pending[(size_t) i];
        numPending = kept;

        for (int note = 0; note < 128; ++note)
        {
            if (! target[(size_t) note])
                continue;

            bool isPending = false;
            for (int i = 0; i < numPending; ++i)
                isPending = isPending || pending[(size_t) i].note == note;

            if (! isPending && (retrigger || ! sustained[(size_t) note]))
            {
                noteOn (out, note, velocity, time);
                sustained[(size_t) note] = true;
            }
        }
    }

    if (settings.mode == PerformMode::Arp)
    {
        rebuildArpNotes();

        if (numArpNotes == 0)
        {
            stopArp (out, time);
        }
        else if (! arpRunning)
        {
            arpRunning = true;
            arpCounter = 0;
            arpLastIndex = -1;
            arpStep (out, time);
            arpToNext = stepSamples;
        }
    }
}

void Performer::stopEverything (juce::MidiBuffer& out, int time)
{
    for (int note = 0; note < 128; ++note)
        noteOff (out, note, time);

    sustained.fill (false);
    numPending = 0;
    arpRunning = false;
    arpNote = -1;
}

void Performer::noteOn (juce::MidiBuffer& out, int note, int noteVelocity, int time)
{
    if (note < 0 || note > 127)
        return;

    if (on[(size_t) note])
        out.addEvent (juce::MidiMessage::noteOff (midiChannel, note), time);

    out.addEvent (juce::MidiMessage::noteOn (midiChannel, note, (juce::uint8) juce::jlimit (1, 127, noteVelocity)), time);
    on[(size_t) note] = true;
}

void Performer::noteOff (juce::MidiBuffer& out, int note, int time)
{
    if (note < 0 || note > 127 || ! on[(size_t) note])
        return;

    out.addEvent (juce::MidiMessage::noteOff (midiChannel, note), time);
    on[(size_t) note] = false;
}

void Performer::rebuildArpNotes()
{
    numArpNotes = 0;
    const int octaves = juce::jlimit (1, 3, settings.arpOctaves);

    for (int octave = 0; octave < octaves; ++octave)
    {
        for (int i = 0; i < chord.numNotes; ++i)
        {
            const int note = chord.notes[(size_t) i];
            if (note == chord.bassNote)
                continue;

            const int shifted = note + 12 * octave;
            if (shifted <= 127 && numArpNotes < (int) arpNotes.size())
                arpNotes[(size_t) numArpNotes++] = shifted;
        }
    }
}

void Performer::arpStep (juce::MidiBuffer& out, int time)
{
    if (arpNote >= 0)
    {
        if (! sustained[(size_t) arpNote])
            noteOff (out, arpNote, time);
        arpNote = -1;
    }

    const int n = numArpNotes;
    if (n <= 0)
        return;

    int index = 0;

    switch (settings.arpPattern)
    {
        case ArpPattern::Down:
            index = n - 1 - (arpCounter % n);
            break;

        case ArpPattern::UpDown:
            if (n > 1)
            {
                const int period = 2 * n - 2;
                const int k = arpCounter % period;
                index = k < n ? k : period - k;
            }
            break;

        case ArpPattern::Random:
            randomState = randomState * 1664525u + 1013904223u;
            index = (int) ((randomState >> 16) % (uint32_t) n);
            if (n > 1 && index == arpLastIndex)
                index = (index + 1) % n;
            break;

        case ArpPattern::Up:
        default:
            index = arpCounter % n;
            break;
    }

    arpCounter = (arpCounter + 1) % (1 << 24);
    arpLastIndex = index;
    arpNote = arpNotes[(size_t) index];
    noteOn (out, arpNote, velocity, time);
    arpGate = stepSamples * 0.8;
}

void Performer::stopArp (juce::MidiBuffer& out, int time)
{
    if (arpNote >= 0 && ! sustained[(size_t) arpNote])
        noteOff (out, arpNote, time);

    arpNote = -1;
    arpRunning = false;
}

Quality Performer::effectiveQuality() const
{
    if (numQualityHeld > 0)
    {
        // Quality keyswitches 0..3 are Major, Minor, Sus, Dim: the same order as Quality.
        return (Quality) (qualityStack[(size_t) (numQualityHeld - 1)] + 1);
    }

    return settings.spec.quality;
}

unsigned Performer::effectiveExtensions() const
{
    // Keyswitches 4..7 line up with the Extension bits.
    return settings.spec.extensions | ((keyswitchMask >> 4) & 0xfu) | progressionExtensions;
}

void Performer::publish()
{
    uint32_t packed = 0;
    if (numRoots > 0)
        packed = 0x80000000u | ((uint32_t) chord.rootPitchClass << 24) | (chord.intervalMask & 0xffffffu);
    displayChord.store (packed, std::memory_order_relaxed);

    uint64_t low = 0, high = 0;
    for (int note = 0; note < 64; ++note)
    {
        if (on[(size_t) note])        low  |= (uint64_t) 1 << note;
        if (on[(size_t) (note + 64)]) high |= (uint64_t) 1 << note;
    }
    soundingLow.store (low, std::memory_order_relaxed);
    soundingHigh.store (high, std::memory_order_relaxed);
    heldKeyswitches.store (keyswitchMask, std::memory_order_relaxed);
}

} // namespace posy
