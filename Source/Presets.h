// Presets: the built-in ones and the user's own.
//
// A preset is a JSON file holding every setting. The Rust standalone app reads
// and writes the same files in the same folder, so presets are shared between
// the two.
#pragma once

#include <juce_core/juce_core.h>

#include <map>
#include <optional>
#include <vector>

namespace posy
{

/** Settings by parameter id, as plain values: a choice's index, 0 or 1 for a switch. */
using PresetValues = std::map<juce::String, float>;

struct Preset
{
    juce::String name;
    PresetValues values;
};

/** Every setting at its starting value. */
PresetValues defaultPresetValues();

/** The built-in presets, in the order they are listed. */
const std::vector<Preset>& factoryPresets();

/** Documents / Posy / Presets. */
juce::File userPresetFolder();

/** Documents / Posy / MIDI: where progressions dragged out as MIDI are written. */
juce::File userMidiFolder();

/** Documents / Posy / midi-map.json: which pads, knobs and keys work which controls.
    The plugin and the standalone app share it. */
juce::File userMidiMapFile();

/** Every readable preset in a folder, sorted by name. Files that do not parse are skipped. */
std::vector<Preset> loadPresetFolder (const juce::File& folder);

/** Writes a preset into a folder, replacing one of the same name. */
juce::Result savePreset (const juce::File& folder, const Preset&, juce::File* writtenTo = nullptr);

/** Removes a preset's file from a folder. */
bool deletePreset (const juce::File& folder, const juce::String& name);

/** A file name that is safe on every system, made from a preset name. */
juce::String presetFileStem (const juce::String& name);

juce::String presetToJson (const Preset&);
std::optional<Preset> presetFromJson (const juce::String& json);

} // namespace posy
