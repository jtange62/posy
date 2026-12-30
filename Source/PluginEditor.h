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
    /** Marks the keys that belong to the key with a dot. */
    void setScaleShown (bool shouldShow, int keyRoot, posy::Scale);

    void drawWhiteNote (int note, juce::Graphics&, juce::Rectangle<float> area, bool isDown, bool isOver,
                        juce::Colour lineColour, juce::Colour textColour) override;
    void drawBlackNote (int note, juce::Graphics&, juce::Rectangle<float> area, bool isDown, bool isOver,
                        juce::Colour fillColour) override;

private:
    bool isSounding (int note) const;
    /** The colour of the dot on a key, if it belongs to the key being shown. */
    std::optional<juce::Colour> scaleDot (int note) const;

    uint64_t soundingLow = 0, soundingHigh = 0;
    bool keyswitchesShown = true, scaleShown = false;
    int scaleRoot = 0;
    std::array<int, 7> scaleSteps {};
};

/** The circle of fifths. It lights the chords that fit the key; click a major or
    minor chord to make it the key. */
class CircleOfFifths final : public juce::Component
{
public:
    static constexpr int diameter = 232;

    std::function<void (int keyRoot, bool minor)> onKeyChosen;

    void setKey (int keyRoot, posy::Scale, int progression);
    void setSounding (uint32_t chordBits);
    /** The chord at a point, if there is one there. */
    std::optional<posy::CirclePlace> placeAt (juce::Point<float>) const;

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    void setHovered (std::optional<posy::CirclePlace>);

    int keyRoot = 0, progression = -1;
    posy::Scale scale = posy::Scale::Major;
    std::optional<posy::CirclePlace> sounding, hovered;
};

/** The seven chords of the key as buttons: hold one to hear it. */
class KeyChordStrip final : public juce::Component
{
public:
    ~KeyChordStrip() override { release(); }

    std::function<void (int note, bool down)> onKey;

    void setKey (int keyRoot, posy::Scale, int progression);
    void setSounding (uint32_t chordBits);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    /** Where one of the seven buttons is, within the strip. */
    juce::Rectangle<float> cell (int index) const;

private:
    int indexAt (juce::Point<float>) const;
    void release();

    std::array<posy::KeyChord, 7> chords = posy::chordsInKey (0, posy::Scale::Major);
    int progression = -1, heldNote = -1, hovered = -1, soundingRoot = -1;
    posy::Triad soundingTriad = posy::Triad::Major;
};

/** Starts and stops the progression: a triangle, or a square while playing.
    While it waits for the host to play again it is drawn as an outline. */
class PlayButton final : public juce::Button
{
public:
    PlayButton() : juce::Button ("Play") {}
    void setWaiting (bool);
    void paintButton (juce::Graphics&, bool over, bool down) override;

private:
    bool waiting = false;
};

/** Plays the progression for as long as it is held down. */
class HoldButton final : public juce::Button
{
public:
    HoldButton() : juce::Button ("Hold") {}
    void paintButton (juce::Graphics&, bool over, bool down) override;
};

/** Drag it into a DAW to drop the chosen progression there as a MIDI clip. */
class MidiDragHandle final : public juce::Component,
                             public juce::SettableTooltipClient
{
public:
    MidiDragHandle();

    /** Asked for the MIDI file when a drag starts. An invalid file cancels the drag. */
    std::function<juce::File()> onFileNeeded;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override  { repaint(); }
    void mouseExit (const juce::MouseEvent&) override   { repaint(); }
    void enablementChanged() override                   { repaint(); }

private:
    bool dragging = false;
};

/** Lies over the window while MAP is on: it marks every control that can be
    mapped, shows what each is mapped to, and takes the clicks meant for them. */
class MapOverlay final : public juce::Component
{
public:
    MapOverlay()   { setWantsKeyboardFocus (true); }

    std::function<juce::Rectangle<int> (int target)> boundsOf;   // empty if the control is not there
    std::function<juce::String (int target)> textOf;             // what it is mapped to
    std::function<void (int target)> onChosen, onCleared;
    juce::Rectangle<int> hintArea;

    void setChosen (int target);
    int chosen() const   { return chosenTarget; }

    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    int targetAt (juce::Point<int>) const;

    int chosenTarget = -1;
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
    /** Where progressions dragged out as MIDI are written (Documents / Posy / MIDI unless a test moves it). */
    void setMidiFolder (const juce::File& folder)   { midiFolder = folder; }

    /** Holds one of the chosen progression's chords, by its place, as pressing it
        with the mouse does; releaseStep lets go. A playing progression stops. */
    void pressStep (int index);
    void releaseStep();
    int numSteps() const                            { return (int) stepKeys.size(); }

    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    bool keyStateChanged (bool isKeyDown) override;

    /** MAP mode: click a marked control, then press the pad, turn the knob or
        type the key that should work it. */
    void setMapMode (bool shouldMap);
    bool isMapMode() const                          { return mapMode; }
    /** Chooses the control to map, as clicking it in MAP mode does; -1 for none. */
    void chooseMapTarget (int target);
    /** Where a mappable control is in the window, at its natural size; empty if it is not shown. */
    juce::Rectangle<int> mapTargetBounds (int target) const;
    /** What a control is mapped to, as shown on it in MAP mode: "C2", "CC 21", "Q". */
    juce::String mapTargetText (int target) const;

    /** Sets a parameter from its plain value, as one edit the host can undo. */
    void setParameter (const char* paramId, float value);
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
    void updateKeySection (uint32_t chordBits, bool chordChanged);

    void takeLearnedMapping();
    void refreshTypingKeys();
    void releaseMappedKeys();

    PosyProcessor& processor;
    PosyLookAndFeel lookAndFeel;

    juce::TextButton mapButton { "MAP" };
    MapOverlay mapOverlay;
    bool mapMode = false;
    std::vector<std::pair<int, int>> mappedKeysDown;   // typing keys being held: key code, the control it works
    int lastMappedStep = -1, lastMapSteps = -1;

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

    CircleOfFifths circle;
    KeyChordStrip keyChords;
    juce::ComboBox progressionBox, rhythmBox;
    PlayButton playButton;
    HoldButton holdButton;
    bool holdDown = false;
    MidiDragHandle midiDrag;
    juce::File midiFolder;
    juce::TooltipWindow tooltips { this, 500 };
    juce::StringArray stepNames;
    std::vector<posy::ProgressionStep> stepKeys;   // the key each of those chords is played with
    int heldStep = -1, hoveredStep = -1;
    juce::Rectangle<float> stepCell (int index) const;
    int stepAt (juce::Point<float>) const;
    void setHoveredStep (int index);
    juce::String keyText;
    juce::Rectangle<int> keyPanel, progressionPanel, stepsArea, rhythmArea;

    // Everything is laid out at the natural size, then scaled to fit the window by this.
    juce::AffineTransform layout;
    void repaintArea (juce::Rectangle<int> area);
    juce::Point<float> inLayout (juce::Point<float> inWindow) const;
    int lastKeyRoot = -1, lastScale = -1, lastProgression = -2, lastStep = -2, lastRhythm = -1;
    bool lastPlaying = false, lastWaiting = false, lastKeyLock = false;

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
