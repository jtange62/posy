#pragma once

#include <array>
#include <atomic>
#include <string>

namespace posy
{

/** The controls a pad, a knob or a typing key can be mapped to, by number. */
namespace maptarget
{
    constexpr int play = 0;                          // starts and stops the progression
    constexpr int hold = 1;                          // plays the progression while held
    constexpr int firstStep = 2, numSteps = 16;      // the chords of the chosen progression
    constexpr int firstChord = 18, numChords = 7;    // the chords of the key
    constexpr int firstPad = 25, numPads = 8;        // Maj, Min, Sus, Dim, 6, m7, M7, 9
    constexpr int firstMode = 33, numModes = 3;      // Chord, Strum, Arp
    constexpr int presetPrevious = 36, presetNext = 37;
    constexpr int firstKnob = 38, numKnobs = 8;      // Voicing ... Volume
    constexpr int count = 46;

    constexpr bool isKnob (int target)   { return target >= firstKnob && target < firstKnob + numKnobs; }
    constexpr bool isStep (int target)   { return target >= firstStep && target < firstStep + numSteps; }
    constexpr bool isChord (int target)  { return target >= firstChord && target < firstChord + numChords; }

    /** True for the ones that sound for as long as they are held, which the audio
        thread acts on itself; the rest change a setting once when pressed. */
    constexpr bool isPlayed (int target) { return target == play || target == hold || isStep (target) || isChord (target); }
}

inline const char* const mapKnobIds[maptarget::numKnobs] = { "voicing", "tone", "attack", "release", "chorus", "delay", "reverb", "volume" };

/** The name a target is saved under. */
inline std::string mapTargetId (int target)
{
    using namespace maptarget;

    if (target == play)            return "play";
    if (target == hold)            return "hold";
    if (isStep (target))           return "step" + std::to_string (target - firstStep + 1);
    if (isChord (target))          return "chord" + std::to_string (target - firstChord + 1);
    if (target >= firstPad && target < firstPad + numPads)    return "pad" + std::to_string (target - firstPad + 1);
    if (target >= firstMode && target < firstMode + numModes) return "mode" + std::to_string (target - firstMode + 1);
    if (target == presetPrevious)  return "presetPrevious";
    if (target == presetNext)      return "presetNext";
    if (isKnob (target))           return mapKnobIds[target - firstKnob];
    return {};
}

/** The target saved under a name, or -1. */
inline int mapTargetFromId (const std::string& id)
{
    for (int target = 0; target < maptarget::count; ++target)
        if (mapTargetId (target) == id)
            return target;

    return -1;
}

//==============================================================================
/** What a target is mapped to: a MIDI note, a MIDI controller or a typing key. */
struct MapSource
{
    enum Kind { none, note, cc, key };

    Kind kind = none;
    int number = 0;   // the note, the controller, or a key code (see mapKeyName)

    bool operator== (const MapSource& other) const { return kind == other.kind && (kind == none || number == other.number); }
    bool operator!= (const MapSource& other) const { return ! (*this == other); }
};

/** Typing keys that can be mapped: letters and digits by their character, and
    the function keys from this code up. Space is never one: it belongs to the host. */
constexpr int mapKeyF1 = 0x101;

constexpr bool isMapKey (int code)
{
    return (code >= 'A' && code <= 'Z') || (code >= '0' && code <= '9') || (code >= mapKeyF1 && code < mapKeyF1 + 12);
}

/** "Q", "7", "F5"; empty if the code is not a mappable key. */
inline std::string mapKeyName (int code)
{
    if (! isMapKey (code))
        return {};

    return code >= mapKeyF1 ? "F" + std::to_string (code - mapKeyF1 + 1) : std::string (1, (char) code);
}

/** The code of a key by its name, or 0. */
inline int mapKeyCode (const std::string& name)
{
    if (name.size() == 1)
    {
        const int c = name[0] >= 'a' && name[0] <= 'z' ? name[0] - 'a' + 'A' : name[0];
        return isMapKey (c) ? c : 0;
    }

    if ((name.size() == 2 || name.size() == 3) && (name[0] == 'F' || name[0] == 'f'))
    {
        int number = 0;
        for (size_t i = 1; i < name.size(); ++i)
        {
            if (name[i] < '0' || name[i] > '9')
                return 0;
            number = number * 10 + (name[i] - '0');
        }

        return number >= 1 && number <= 12 && name[1] != '0' ? mapKeyF1 + number - 1 : 0;
    }

    return 0;
}

/** Controllers that keep their usual meaning and cannot be mapped: the sustain
    pedal, and the channel-mode messages (all sound off, all notes off ...). */
constexpr bool isMappableController (int number)
{
    return number >= 0 && number < 120 && number != 64;
}

//==============================================================================
/** Which pad, knob or key works which control. Each control can have one MIDI
    source and one typing key, and no source works two controls.

    It is changed from the message thread; the audio thread only looks up notes
    and controllers, which it can do at any time. */
class MidiMap
{
public:
    MidiMap() { clearAll(); }

    /** Maps a control. A note or controller replaces its MIDI source, a key its
        typing key; the source is taken away from any control that had it. */
    void set (int target, MapSource source)
    {
        if (target < 0 || target >= maptarget::count || source.kind == MapSource::none)
            return;

        // A knob follows a controller; nothing else can turn it.
        if (maptarget::isKnob (target) && source.kind != MapSource::cc)
            return;

        if (source.kind == MapSource::key ? ! isMapKey (source.number)
                                          : (source.number < 0 || source.number > 127
                                             || (source.kind == MapSource::cc && ! isMappableController (source.number))))
            return;

        for (int other = 0; other < maptarget::count; ++other)
        {
            if (midiSources[(size_t) other] == source)  midiSources[(size_t) other] = {};
            if (keySources[(size_t) other] == source)   keySources[(size_t) other] = {};
        }

        (source.kind == MapSource::key ? keySources : midiSources)[(size_t) target] = source;
        rebuild();
    }

    void clear (int target)
    {
        if (target >= 0 && target < maptarget::count)
        {
            midiSources[(size_t) target] = {};
            keySources[(size_t) target] = {};
            rebuild();
        }
    }

    void clearAll()
    {
        midiSources.fill ({});
        keySources.fill ({});
        rebuild();
    }

    /** The note or controller a control is mapped to, if any. */
    MapSource midi (int target) const   { return target >= 0 && target < maptarget::count ? midiSources[(size_t) target] : MapSource(); }
    /** The typing key a control is mapped to, if any. */
    MapSource key (int target) const    { return target >= 0 && target < maptarget::count ? keySources[(size_t) target] : MapSource(); }

    int targetForKey (int keyCode) const
    {
        for (int target = 0; target < maptarget::count; ++target)
            if (keySources[(size_t) target].kind == MapSource::key && keySources[(size_t) target].number == keyCode)
                return target;

        return -1;
    }

    // These three can be called from the audio thread.
    int targetForNote (int note) const        { return byNote[(size_t) (note & 127)].load (std::memory_order_relaxed); }
    int targetForController (int cc) const    { return byController[(size_t) (cc & 127)].load (std::memory_order_relaxed); }
    bool hasMidi() const                      { return anyMidi.load (std::memory_order_relaxed); }

private:
    void rebuild()
    {
        std::array<int, 128> notes, controllers;
        notes.fill (-1);
        controllers.fill (-1);
        bool any = false;

        for (int target = 0; target < maptarget::count; ++target)
        {
            const auto source = midiSources[(size_t) target];

            if (source.kind == MapSource::note)     notes[(size_t) source.number] = target;
            else if (source.kind == MapSource::cc)  controllers[(size_t) source.number] = target;

            any = any || source.kind != MapSource::none;
        }

        for (size_t i = 0; i < 128; ++i)
        {
            byNote[i].store (notes[i], std::memory_order_relaxed);
            byController[i].store (controllers[i], std::memory_order_relaxed);
        }

        anyMidi.store (any, std::memory_order_relaxed);
    }

    std::array<MapSource, maptarget::count> midiSources, keySources;
    std::array<std::atomic<int>, 128> byNote, byController;
    std::atomic<bool> anyMidi { false };
};

} // namespace posy
