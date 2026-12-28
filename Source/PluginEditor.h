#pragma once

#include "PluginProcessor.h"

namespace colours
{
    inline const juce::Colour background { 0xff15171d };
    inline const juce::Colour panel      { 0xff1e2129 };
    inline const juce::Colour edge       { 0xff2c303b };
    inline const juce::Colour pad        { 0xff2a2e39 };
    inline const juce::Colour text       { 0xffefe6d5 };
    inline const juce::Colour muted      { 0xff8b90a0 };
    inline const juce::Colour coral      { 0xffff7a59 };  // chord type
    inline const juce::Colour teal       { 0xff4fd1b5 };  // extensions
    inline const juce::Colour gold       { 0xffffc857 };  // sounding notes
}

class PosyLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    PosyLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float position,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return juce::FontOptions (13.0f, juce::Font::bold); }
    juce::Font getComboBoxFont (juce::ComboBox&) override          { return juce::FontOptions (13.0f); }
    juce::Font getPopupMenuFont() override                         { return juce::FontOptions (13.0f); }
};

/** One of the eight chord pads. */
class PadButton final : public juce::Button
{
public:
    PadButton (const juce::String& label, const juce::String& keyHint, juce::Colour accentColour);

    void setHeld (bool shouldBeHeld);
    void setHintVisible (bool shouldShow);
    void paintButton (juce::Graphics&, bool over, bool down) override;

private:
    juce::String hint;
    juce::Colour accent;
    bool held = false, hintVisible = true;
};

/** Rotary control with a caption underneath. */
class Knob final : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState&, const char* paramId, const juce::String& caption, bool bipolar);
    void resized() override;
    void parentHierarchyChanged() override;

private:
    juce::Slider slider;
    juce::Label label;
    juce::AudioProcessorValueTreeState::SliderAttachment attachment;
};

/** On-screen keyboard that marks the keyswitch keys and lights the notes being played. */
class PosyKeyboard final : public juce::MidiKeyboardComponent
{
public:
    explicit PosyKeyboard (juce::MidiKeyboardState&);

    void setSounding (uint64_t low, uint64_t high);
    void setKeyswitchesShown (bool shouldShow);

    void drawWhiteNote (int note, juce::Graphics&, juce::Rectangle<float> area, bool isDown, bool isOver,
                        juce::Colour lineColour, juce::Colour textColour) override;
    void drawBlackNote (int note, juce::Graphics&, juce::Rectangle<float> area, bool isDown, bool isOver,
                        juce::Colour fillColour) override;

private:
    bool isSounding (int note) const;

    uint64_t soundingLow = 0, soundingHigh = 0;
    bool keyswitchesShown = true;
};

/** The preset list. It can refresh itself just before it opens. */
class PresetBox final : public juce::ComboBox
{
public:
    std::function<void()> onAboutToShow;

    void showPopup() override
    {
        if (onAboutToShow != nullptr)
            onAboutToShow();

        juce::ComboBox::showPopup();
    }
};

class PosyEditor final : public juce::AudioProcessorEditor,
                         private juce::Timer
{
public:
    explicit PosyEditor (PosyProcessor&);
    ~PosyEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    /** Where your own presets are kept; Documents / Posy / Presets unless changed. */
    void setPresetFolder (const juce::File&);
    void openSaveDialog (const juce::String& suggestedName);
    void openDeleteDialog();

private:
    using ComboAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;

    void timerCallback() override;
    void setUpCombo (juce::ComboBox&, const char* paramId);
    void updateModeControls (int mode);

    const posy::Preset* loadedPreset() const;
    void reloadUserPresets();
    void refreshPresetControls();
    void stepPreset (int direction);
    void savePresetAs (const juce::String& name);
    void deleteLoadedPreset();
    void showDialog (juce::AlertWindow*, std::function<void (juce::AlertWindow&)> onConfirm);
    void say (const juce::String& message);

    PosyProcessor& processor;
    PosyLookAndFeel lookAndFeel;

    juce::ComboBox soundBox, keyBox, scaleBox, voicingModeBox, spreadBox, arpPatternBox, arpRateBox, arpOctavesBox;
    juce::ToggleButton keyLockButton { "Key lock" }, bassButton { "Bass note" }, keyswitchButton { "Keyswitches" };
    juce::Slider strumSlider;
    juce::Label strumLabel, voicingLabel;

    PresetBox presetBox;
    juce::TextButton previousButton { "<" }, nextButton { ">" }, saveButton { "Save" }, saveAsButton { "Save as" },
                     deleteButton { "Delete" };
    juce::File presetFolder;
    std::vector<posy::Preset> userPresets;
    juce::Component::SafePointer<juce::AlertWindow> dialog;
    juce::String shownPreset, statusText;
    juce::uint32 statusTime = 0;
    bool presetListStale = true;

    juce::OwnedArray<PadButton> pads;
    juce::OwnedArray<juce::TextButton> modeButtons;
    juce::OwnedArray<Knob> knobs;
    PosyKeyboard keyboard;

    std::vector<std::unique_ptr<ComboAttachment>> comboAttachments;
    std::vector<std::unique_ptr<ButtonAttachment>> buttonAttachments;
    std::unique_ptr<SliderAttachment> strumAttachment;
    std::unique_ptr<juce::ParameterAttachment> qualityAttachment, modeAttachment;

    juce::Rectangle<int> presetRow, statusArea, chordPanel, padPanel, playPanel, knobPanel;
    juce::String chordText, notesText;

    uint32_t lastChord = 0xffffffffu, lastKeyswitches = 0xffffffffu;
    uint64_t lastLow = ~(uint64_t) 0, lastHigh = ~(uint64_t) 0;
    int lastMode = -1;
    bool lastKeyswitchesOn = false, firstUpdate = true;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PosyEditor)
};
