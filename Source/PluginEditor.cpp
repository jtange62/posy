#include "PluginEditor.h"

namespace
{
    constexpr int editorWidth = 940;
    constexpr int editorHeight = 612;

    // Places in the preset list: built-in presets count up from the first number, your own from the second.
    constexpr int factoryItemId = 1;
    constexpr int userItemId = 1001;

    juce::Font font (float height, bool bold = false)
    {
        return juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain);
    }
}

//==============================================================================
PosyLookAndFeel::PosyLookAndFeel()
{
    setColour (juce::ComboBox::backgroundColourId, colours::pad);
    setColour (juce::ComboBox::outlineColourId, colours::edge);
    setColour (juce::ComboBox::textColourId, colours::text);
    setColour (juce::ComboBox::arrowColourId, colours::muted);

    setColour (juce::PopupMenu::backgroundColourId, colours::panel);
    setColour (juce::PopupMenu::textColourId, colours::text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, colours::coral);
    setColour (juce::PopupMenu::highlightedTextColourId, colours::background);

    setColour (juce::TextButton::buttonColourId, colours::pad);
    setColour (juce::TextButton::buttonOnColourId, colours::coral);
    setColour (juce::TextButton::textColourOffId, colours::text);
    setColour (juce::TextButton::textColourOnId, colours::background);

    setColour (juce::ToggleButton::textColourId, colours::text);
    setColour (juce::ToggleButton::tickColourId, colours::teal);
    setColour (juce::ToggleButton::tickDisabledColourId, colours::muted);

    setColour (juce::Slider::trackColourId, colours::teal);
    setColour (juce::Slider::backgroundColourId, colours::pad);
    setColour (juce::Slider::thumbColourId, colours::text);
    setColour (juce::Slider::rotarySliderFillColourId, colours::teal);
    setColour (juce::Slider::textBoxTextColourId, colours::text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);

    setColour (juce::AlertWindow::backgroundColourId, colours::panel);
    setColour (juce::AlertWindow::textColourId, colours::text);
    setColour (juce::AlertWindow::outlineColourId, colours::edge);
    setColour (juce::TextEditor::backgroundColourId, colours::background);
    setColour (juce::TextEditor::textColourId, colours::text);
    setColour (juce::TextEditor::outlineColourId, colours::edge);
    setColour (juce::TextEditor::focusedOutlineColourId, colours::coral);
    setColour (juce::TextEditor::highlightColourId, colours::coral.withAlpha (0.35f));
    setColour (juce::TextEditor::highlightedTextColourId, colours::text);
    setColour (juce::CaretComponent::caretColourId, colours::text);

    setColour (juce::Label::textColourId, colours::muted);
    setColour (juce::BubbleComponent::backgroundColourId, colours::panel);
    setColour (juce::BubbleComponent::outlineColourId, colours::edge);
    setColour (juce::TooltipWindow::textColourId, colours::text);
}

void PosyLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float position,
                                        float startAngle, float endAngle, juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (4.0f);
    const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto centre = bounds.getCentre();
    const float lineWidth = 4.0f;
    const float arcRadius = radius - lineWidth * 0.5f;
    const float angle = startAngle + position * (endAngle - startAngle);
    const juce::PathStrokeType stroke (lineWidth, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

    juce::Path track;
    track.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, startAngle, endAngle, true);
    g.setColour (colours::edge);
    g.strokePath (track, stroke);

    // Controls that trim around a centre value fill from the middle rather than the start.
    const bool bipolar = (bool) slider.getProperties()["bipolar"];
    const float from = bipolar ? (startAngle + endAngle) * 0.5f : startAngle;

    if (std::abs (angle - from) > 0.01f)
    {
        juce::Path value;
        value.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f,
                             juce::jmin (from, angle), juce::jmax (from, angle), true);
        g.setColour (slider.findColour (juce::Slider::rotarySliderFillColourId));
        g.strokePath (value, stroke);
    }

    const float bodyRadius = radius - 9.0f;
    g.setColour (slider.isMouseOverOrDragging() ? colours::pad.brighter (0.12f) : colours::pad);
    g.fillEllipse (juce::Rectangle<float> (bodyRadius * 2.0f, bodyRadius * 2.0f).withCentre (centre));

    juce::Path pointer;
    pointer.addRoundedRectangle (-1.5f, -bodyRadius + 3.0f, 3.0f, bodyRadius * 0.5f, 1.5f);
    g.setColour (colours::text);
    g.fillPath (pointer, juce::AffineTransform::rotation (angle).translated (centre.x, centre.y));
}

void PosyLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour&,
                                            bool over, bool down)
{
    auto fill = button.findColour (button.getToggleState() ? juce::TextButton::buttonOnColourId
                                                           : juce::TextButton::buttonColourId);
    if (down)      fill = fill.darker (0.12f);
    else if (over) fill = fill.brighter (0.1f);

    g.setColour (fill);
    g.fillRoundedRectangle (button.getLocalBounds().toFloat().reduced (0.5f), 7.0f);
}

//==============================================================================
PadButton::PadButton (const juce::String& label, const juce::String& keyHint, juce::Colour accentColour)
    : juce::Button (label), hint (keyHint), accent (accentColour)
{
}

void PadButton::setHeld (bool shouldBeHeld)
{
    if (held != shouldBeHeld)
    {
        held = shouldBeHeld;
        repaint();
    }
}

void PadButton::setHintVisible (bool shouldShow)
{
    if (hintVisible != shouldShow)
    {
        hintVisible = shouldShow;
        repaint();
    }
}

void PadButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    const auto area = getLocalBounds().toFloat().reduced (1.5f);
    const bool lit = getToggleState();

    auto fill = lit ? accent : (held ? colours::pad.interpolatedWith (accent, 0.4f) : colours::pad);
    if (down)                fill = fill.darker (0.12f);
    else if (over && ! lit) fill = fill.brighter (0.1f);

    g.setColour (fill);
    g.fillRoundedRectangle (area, 10.0f);
    g.setColour (lit || held ? accent : colours::edge);
    g.drawRoundedRectangle (area, 10.0f, 1.5f);

    auto textArea = getLocalBounds();
    if (hintVisible)
    {
        g.setColour (lit ? colours::background.withAlpha (0.7f) : colours::muted);
        g.setFont (font (11.0f));
        g.drawText (hint, textArea.removeFromBottom (24).withTrimmedBottom (8), juce::Justification::centred);
        textArea.removeFromTop (10);
    }

    g.setColour (lit ? colours::background : colours::text);
    g.setFont (font (24.0f, true));
    g.drawText (getName(), textArea, juce::Justification::centred);
}

//==============================================================================
Knob::Knob (juce::AudioProcessorValueTreeState& apvts, const char* paramId, const juce::String& caption, bool bipolar)
    : slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox),
      attachment (apvts, paramId, slider)
{
    slider.getProperties().set ("bipolar", bipolar);
    addAndMakeVisible (slider);

    label.setText (caption, juce::dontSendNotification);
    label.setJustificationType (juce::Justification::centred);
    label.setFont (font (12.0f));
    addAndMakeVisible (label);
}

void Knob::parentHierarchyChanged()
{
    // Show the value bubble inside the editor rather than as a separate desktop window.
    slider.setPopupDisplayEnabled (true, true, getParentComponent());
}

void Knob::resized()
{
    auto area = getLocalBounds();
    label.setBounds (area.removeFromBottom (18));
    slider.setBounds (area);
}

//==============================================================================
PosyKeyboard::PosyKeyboard (juce::MidiKeyboardState& state)
    : juce::MidiKeyboardComponent (state, juce::MidiKeyboardComponent::horizontalKeyboard)
{
    setAvailableRange (36, 96);
    setOctaveForMiddleC (4);
    setScrollButtonsVisible (false);
    setKeyPressBaseOctave (5);
}

void PosyKeyboard::setSounding (uint64_t low, uint64_t high)
{
    if (low != soundingLow || high != soundingHigh)
    {
        soundingLow = low;
        soundingHigh = high;
        repaint();
    }
}

void PosyKeyboard::setKeyswitchesShown (bool shouldShow)
{
    if (keyswitchesShown != shouldShow)
    {
        keyswitchesShown = shouldShow;
        repaint();
    }
}

bool PosyKeyboard::isSounding (int note) const
{
    if (note < 0 || note > 127)
        return false;

    return note < 64 ? ((soundingLow >> note) & 1) != 0
                     : ((soundingHigh >> (note - 64)) & 1) != 0;
}

void PosyKeyboard::drawWhiteNote (int note, juce::Graphics& g, juce::Rectangle<float> area, bool isDown, bool isOver,
                                  juce::Colour, juce::Colour)
{
    static const char* const keyswitchLabels[] = { "Maj", "Min", "Sus", "Dim", "6", "m7", "M7", "9" };

    const int keyswitch = keyswitchesShown ? posy::Performer::keyswitchIndex (note) : -1;
    const auto accent = keyswitch < 4 ? colours::coral : colours::teal;

    auto fill = colours::text;
    if (keyswitch >= 0)        fill = isDown ? accent : accent.interpolatedWith (colours::text, 0.6f);
    else if (isSounding (note)) fill = colours::gold;
    else if (isDown)           fill = colours::text.darker (0.25f);

    if (isOver && ! isDown)
        fill = fill.darker (0.06f);

    g.setColour (fill);
    g.fillRoundedRectangle (area.withTrimmedRight (1.0f).withTrimmedTop (-4.0f), 3.0f);

    const auto labelArea = area.withTrimmedRight (1.0f).removeFromBottom (18.0f);

    if (keyswitch >= 0)
    {
        g.setColour (colours::background);
        g.setFont (font (10.5f, true));
        g.drawText (keyswitchLabels[keyswitch], labelArea, juce::Justification::centred);
    }
    else if (note % 12 == 0)
    {
        g.setColour (colours::background.withAlpha (0.45f));
        g.setFont (font (10.0f));
        g.drawText (juce::String (posy::noteName (note)), labelArea, juce::Justification::centred);
    }
}

void PosyKeyboard::drawBlackNote (int note, juce::Graphics& g, juce::Rectangle<float> area, bool isDown, bool,
                                  juce::Colour)
{
    const bool unused = keyswitchesShown && note >= posy::Performer::keyswitchLow && note <= posy::Performer::keyswitchHigh;

    auto fill = colours::background;
    if (unused)                 fill = juce::Colour (0xff4a4e5a);
    else if (isSounding (note)) fill = colours::gold.darker (0.25f);
    else if (isDown)            fill = colours::muted;

    g.setColour (fill);
    g.fillRoundedRectangle (area.withTrimmedTop (-4.0f), 2.5f);
}

//==============================================================================
PosyEditor::PosyEditor (PosyProcessor& p)
    : juce::AudioProcessorEditor (&p), processor (p), keyboard (p.keyboardState)
{
    setLookAndFeel (&lookAndFeel);
    auto& apvts = processor.apvts;

    setUpCombo (soundBox, ids::sound);
    setUpCombo (keyBox, ids::keyRoot);
    setUpCombo (scaleBox, ids::scale);
    setUpCombo (voicingModeBox, ids::voicingMode);
    setUpCombo (spreadBox, ids::spread);
    setUpCombo (arpPatternBox, ids::arpPattern);
    setUpCombo (arpRateBox, ids::arpRate);
    setUpCombo (arpOctavesBox, ids::arpOctaves);

    // Presets
    presetFolder = posy::userPresetFolder();
    presetBox.setComponentID ("presetList");
    presetBox.setTextWhenNothingSelected ("Unsaved settings");
    presetBox.onAboutToShow = [this]
    {
        // Pick up presets saved elsewhere, such as from the standalone app.
        reloadUserPresets();
        refreshPresetControls();
    };
    presetBox.onChange = [this]
    {
        const int id = presetBox.getSelectedId();
        const auto& factory = posy::factoryPresets();

        if (id >= userItemId && id - userItemId < (int) userPresets.size())
            processor.applyPreset (userPresets[(size_t) (id - userItemId)], true);
        else if (id >= factoryItemId && id - factoryItemId < (int) factory.size())
            processor.applyPreset (factory[(size_t) (id - factoryItemId)], false);

        refreshPresetControls();
    };

    previousButton.onClick = [this] { stepPreset (-1); };
    nextButton.onClick = [this] { stepPreset (1); };
    saveButton.onClick = [this]
    {
        // Your own preset is saved straight over; anything else needs a name first.
        if (const auto* preset = loadedPreset(); preset != nullptr && processor.loadedPresetIsUser())
            savePresetAs (preset->name);
        else
            saveAsButton.onClick();
    };
    saveAsButton.onClick = [this]
    {
        const auto name = loadedPreset() != nullptr ? processor.loadedPresetName() : juce::String();
        openSaveDialog (name == "Init" ? juce::String() : name);
    };
    deleteButton.onClick = [this] { openDeleteDialog(); };

    previousButton.setComponentID ("presetPrevious");
    nextButton.setComponentID ("presetNext");
    saveButton.setComponentID ("presetSave");
    saveAsButton.setComponentID ("presetSaveAs");
    deleteButton.setComponentID ("presetDelete");

    for (auto* component : std::initializer_list<juce::Component*> { &presetBox, &previousButton, &nextButton, &saveButton,
                                                                      &saveAsButton, &deleteButton })
        addAndMakeVisible (component);

    reloadUserPresets();

    const std::pair<juce::ToggleButton*, const char*> toggles[] = {
        { &keyLockButton, ids::keyLock }, { &bassButton, ids::bass }, { &keyswitchButton, ids::keyswitches } };

    for (const auto& [button, id] : toggles)
    {
        addAndMakeVisible (*button);
        buttonAttachments.push_back (std::make_unique<ButtonAttachment> (apvts, id, *button));
    }

    // Chord pads: the top four pick the chord type, the bottom four stack extensions.
    static const char* const padLabels[] = { "Maj", "Min", "Sus", "Dim", "6", "m7", "M7", "9" };
    static const char* const padHints[] = { "C2", "D2", "E2", "F2", "G2", "A2", "B2", "C3" };
    static const char* const extensionIds[] = { ids::ext6, ids::extMin7, ids::extMaj7, ids::ext9 };

    for (int i = 0; i < 8; ++i)
    {
        auto* pad = pads.add (new PadButton (padLabels[i], padHints[i], i < 4 ? colours::coral : colours::teal));
        addAndMakeVisible (pad);

        if (i < 4)
        {
            // Clicking the lit chord type again returns to Auto.
            pad->onClick = [this, i]
            {
                auto* parameter = processor.apvts.getParameter (ids::quality);
                const int current = juce::roundToInt (parameter->convertFrom0to1 (parameter->getValue()));
                qualityAttachment->setValueAsCompleteGesture (current == i + 1 ? 0.0f : (float) (i + 1));
            };
        }
        else
        {
            pad->setClickingTogglesState (true);
            buttonAttachments.push_back (std::make_unique<ButtonAttachment> (apvts, extensionIds[i - 4], *pad));
        }
    }

    qualityAttachment = std::make_unique<juce::ParameterAttachment> (*apvts.getParameter (ids::quality), [this] (float value)
    {
        for (int i = 0; i < 4; ++i)
            pads[i]->setToggleState (juce::roundToInt (value) == i + 1, juce::dontSendNotification);
    });
    qualityAttachment->sendInitialUpdate();

    static const char* const modeLabels[] = { "Chord", "Strum", "Arp" };

    for (int i = 0; i < 3; ++i)
    {
        auto* button = modeButtons.add (new juce::TextButton (modeLabels[i]));
        button->onClick = [this, i] { modeAttachment->setValueAsCompleteGesture ((float) i); };
        addAndMakeVisible (button);
    }

    modeAttachment = std::make_unique<juce::ParameterAttachment> (*apvts.getParameter (ids::mode), [this] (float value)
    {
        for (int i = 0; i < 3; ++i)
            modeButtons[i]->setToggleState (juce::roundToInt (value) == i, juce::dontSendNotification);
    });
    modeAttachment->sendInitialUpdate();

    strumSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    strumSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 58, 22);
    addAndMakeVisible (strumSlider);
    strumAttachment = std::make_unique<SliderAttachment> (apvts, ids::strum, strumSlider);
    strumSlider.setTextValueSuffix (" ms");

    strumLabel.setFont (font (12.0f));
    addAndMakeVisible (strumLabel);

    voicingLabel.setText ("VOICING", juce::dontSendNotification);
    voicingLabel.setFont (font (11.0f, true));
    addAndMakeVisible (voicingLabel);

    knobs.add (new Knob (apvts, ids::voicing, "Voicing", false));
    knobs.add (new Knob (apvts, ids::tone, "Tone", true));
    knobs.add (new Knob (apvts, ids::attack, "Attack", true));
    knobs.add (new Knob (apvts, ids::release, "Release", true));
    knobs.add (new Knob (apvts, ids::chorus, "Chorus", false));
    knobs.add (new Knob (apvts, ids::delay, "Delay", false));
    knobs.add (new Knob (apvts, ids::reverb, "Reverb", false));
    knobs.add (new Knob (apvts, ids::volume, "Volume", false));

    for (auto* knob : knobs)
        addAndMakeVisible (knob);

    addAndMakeVisible (keyboard);

    // Children created before the look-and-feel was set need to pick it up.
    sendLookAndFeelChange();

    setSize (editorWidth, editorHeight);
    timerCallback();
    startTimerHz (30);
}

PosyEditor::~PosyEditor()
{
    stopTimer();
    dialog.deleteAndZero();
    setLookAndFeel (nullptr);
}

void PosyEditor::setUpCombo (juce::ComboBox& box, const char* paramId)
{
    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (processor.apvts.getParameter (paramId)))
        box.addItemList (choice->choices, 1);

    addAndMakeVisible (box);
    comboAttachments.push_back (std::make_unique<ComboAttachment> (processor.apvts, paramId, box));
}

//==============================================================================
void PosyEditor::setPresetFolder (const juce::File& folder)
{
    presetFolder = folder;
    reloadUserPresets();
    refreshPresetControls();
}

void PosyEditor::reloadUserPresets()
{
    userPresets = posy::loadPresetFolder (presetFolder);
    presetListStale = true;
}

/** The preset the settings came from, if it is still in the list. */
const posy::Preset* PosyEditor::loadedPreset() const
{
    const auto name = processor.loadedPresetName();
    if (name.isEmpty())
        return nullptr;

    const auto& list = processor.loadedPresetIsUser() ? userPresets : posy::factoryPresets();
    const auto found = std::find_if (list.begin(), list.end(), [&] (const posy::Preset& p) { return p.name == name; });
    return found != list.end() ? &*found : nullptr;
}

/** Brings the list, the name shown in it and the Delete button up to date. */
void PosyEditor::refreshPresetControls()
{
    const auto& factory = posy::factoryPresets();

    if (std::exchange (presetListStale, false))
    {
        presetBox.clear (juce::dontSendNotification);
        presetBox.addSectionHeading ("FACTORY");
        for (size_t i = 0; i < factory.size(); ++i)
            presetBox.addItem (factory[i].name, factoryItemId + (int) i);

        presetBox.addSeparator();
        presetBox.addSectionHeading ("YOURS");
        for (size_t i = 0; i < userPresets.size(); ++i)
            presetBox.addItem (userPresets[i].name, userItemId + (int) i);

        if (userPresets.empty())
        {
            presetBox.addItem ("None saved yet", userItemId - 1);
            presetBox.setItemEnabled (userItemId - 1, false);
        }

        shownPreset = juce::String::charToString (1);  // nothing shown yet
    }

    const auto* preset = loadedPreset();
    const bool isUser = preset != nullptr && processor.loadedPresetIsUser();
    const bool changed = preset != nullptr && ! processor.matches (preset->values);

    // A star marks settings changed since the preset was loaded.
    const auto title = preset == nullptr ? juce::String() : preset->name + (changed ? " *" : "");
    deleteButton.setEnabled (isUser);

    if (title != shownPreset)
    {
        shownPreset = title;

        if (preset != nullptr && ! changed)
        {
            const auto& list = isUser ? userPresets : factory;
            presetBox.setSelectedId ((isUser ? userItemId : factoryItemId) + (int) (preset - list.data()), juce::dontSendNotification);
        }
        else
        {
            presetBox.setSelectedId (0, juce::dontSendNotification);
            presetBox.setText (title, juce::dontSendNotification);
        }
    }
}

/** Steps through the built-in presets, then your own, wrapping round. */
void PosyEditor::stepPreset (int direction)
{
    reloadUserPresets();

    const auto& factory = posy::factoryPresets();
    const int total = (int) (factory.size() + userPresets.size());
    int next = 0;

    if (const auto* preset = loadedPreset())
    {
        const bool isUser = processor.loadedPresetIsUser();
        const int position = isUser ? (int) factory.size() + (int) (preset - userPresets.data()) : (int) (preset - factory.data());
        next = (position + direction + total) % total;
    }

    if (total > 0)
    {
        const bool isUser = next >= (int) factory.size();
        processor.applyPreset (isUser ? userPresets[(size_t) next - factory.size()] : factory[(size_t) next], isUser);
    }

    refreshPresetControls();
}

void PosyEditor::savePresetAs (const juce::String& requestedName)
{
    auto name = requestedName.trim();
    if (name.isEmpty())
    {
        say ("Give the preset a name to save it");
        return;
    }

    // Saving over an existing preset keeps that preset's exact name.
    reloadUserPresets();
    for (const auto& existing : userPresets)
        if (existing.name.equalsIgnoreCase (name))
            name = existing.name;

    if (const auto saved = posy::savePreset (presetFolder, { name, processor.currentValues() }); saved.failed())
    {
        say ("Could not save: " + saved.getErrorMessage());
    }
    else
    {
        processor.setLoadedPreset (name, true);
        say ("Saved \"" + name + "\"");
    }

    reloadUserPresets();
    refreshPresetControls();
}

void PosyEditor::deleteLoadedPreset()
{
    const auto* preset = loadedPreset();
    if (preset == nullptr || ! processor.loadedPresetIsUser())
        return;

    const auto name = preset->name;

    if (posy::deletePreset (presetFolder, name))
    {
        processor.setLoadedPreset ({}, false);
        say ("Deleted \"" + name + "\"");
    }
    else
    {
        say ("Could not delete \"" + name + "\"");
    }

    reloadUserPresets();
    refreshPresetControls();
}

void PosyEditor::openSaveDialog (const juce::String& suggestedName)
{
    auto* window = new juce::AlertWindow ("Save preset",
                                          "Saved in Documents / Posy / Presets.\nA preset of yours with the same name is replaced.",
                                          juce::MessageBoxIconType::NoIcon, this);
    window->addTextEditor ("name", suggestedName, "Name");
    window->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    showDialog (window, [this] (juce::AlertWindow& w) { savePresetAs (w.getTextEditorContents ("name")); });
}

void PosyEditor::openDeleteDialog()
{
    const auto* preset = loadedPreset();
    if (preset == nullptr || ! processor.loadedPresetIsUser())
        return;

    auto* window = new juce::AlertWindow ("Delete preset", "Delete \"" + preset->name + "\"? This removes its file.",
                                          juce::MessageBoxIconType::NoIcon, this);
    window->addButton ("Delete", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    showDialog (window, [this] (juce::AlertWindow&) { deleteLoadedPreset(); });
}

/** Shows a dialog without blocking the host; it closes itself if this window goes away first. */
void PosyEditor::showDialog (juce::AlertWindow* window, std::function<void (juce::AlertWindow&)> onConfirm)
{
    dialog.deleteAndZero();
    dialog = window;
    window->setLookAndFeel (&lookAndFeel);

    juce::Component::SafePointer<PosyEditor> editor (this);
    juce::Component::SafePointer<juce::AlertWindow> safeWindow (window);

    window->enterModalState (true, juce::ModalCallbackFunction::create ([editor, safeWindow, onConfirm = std::move (onConfirm)] (int result)
    {
        if (result == 1 && editor != nullptr && safeWindow != nullptr)
            onConfirm (*safeWindow);
    }), true);
}

void PosyEditor::say (const juce::String& message)
{
    statusText = message;
    statusTime = juce::Time::getMillisecondCounter();
    repaint (statusArea);
}

//==============================================================================
void PosyEditor::updateModeControls (int mode)
{
    const bool strum = mode == (int) posy::PerformMode::Strum;
    const bool arp = mode == (int) posy::PerformMode::Arp;

    strumSlider.setVisible (strum);
    strumLabel.setVisible (! arp);
    strumLabel.setText (strum ? "Strum time" : "Notes sound together", juce::dontSendNotification);
    arpPatternBox.setVisible (arp);
    arpRateBox.setVisible (arp);
    arpOctavesBox.setVisible (arp);
    resized();
}

void PosyEditor::timerCallback()
{
    auto& performer = processor.performer;
    const auto chordBits = performer.displayChord.load (std::memory_order_relaxed);
    const auto low = performer.soundingLow.load (std::memory_order_relaxed);
    const auto high = performer.soundingHigh.load (std::memory_order_relaxed);
    const auto keyswitches = performer.heldKeyswitches.load (std::memory_order_relaxed);
    const int mode = juce::roundToInt (processor.apvts.getRawParameterValue (ids::mode)->load());
    const bool keyswitchesOn = processor.apvts.getRawParameterValue (ids::keyswitches)->load() > 0.5f;

    if (firstUpdate || mode != lastMode)
    {
        lastMode = mode;
        updateModeControls (mode);
    }

    if (firstUpdate || keyswitchesOn != lastKeyswitchesOn)
    {
        lastKeyswitchesOn = keyswitchesOn;
        keyboard.setKeyswitchesShown (keyswitchesOn);
        for (auto* pad : pads)
            pad->setHintVisible (keyswitchesOn);
        repaint (chordPanel);
    }

    if (firstUpdate || chordBits != lastChord || low != lastLow || high != lastHigh)
    {
        lastChord = chordBits;
        lastLow = low;
        lastHigh = high;

        chordText = (chordBits & 0x80000000u) != 0
                        ? juce::String (posy::chordName ((int) ((chordBits >> 24) & 0xfu), chordBits & 0xffffffu))
                        : juce::String();

        juce::StringArray names;
        for (int note = 0; note < 128; ++note)
            if (((note < 64 ? low >> note : high >> (note - 64)) & 1) != 0)
                names.add (posy::noteName (note));
        notesText = names.joinIntoString ("  ");

        keyboard.setSounding (low, high);
        repaint (chordPanel);
    }

    if (firstUpdate || keyswitches != lastKeyswitches)
    {
        lastKeyswitches = keyswitches;
        for (int i = 0; i < pads.size(); ++i)
            pads[i]->setHeld (((keyswitches >> i) & 1u) != 0);
    }

    // The star after the preset name follows the controls.
    refreshPresetControls();

    if (statusText.isNotEmpty() && juce::Time::getMillisecondCounter() - statusTime > 6000)
    {
        statusText.clear();
        repaint (statusArea);
    }

    firstUpdate = false;
}

void PosyEditor::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);

    // Header
    g.setColour (colours::text);
    g.setFont (font (28.0f, true));
    g.drawText ("posy", 20, 12, 70, 36, juce::Justification::centredLeft);
    g.setColour (colours::coral);
    g.fillEllipse (86.0f, 34.0f, 7.0f, 7.0f);
    g.setColour (colours::muted);
    g.setFont (font (12.0f));
    g.drawText ("one-key chords", 104, 16, 140, 32, juce::Justification::centredLeft);

    g.setFont (font (11.0f, true));
    g.drawText ("SOUND", soundBox.getBounds().translated (-58, 0).withWidth (50), juce::Justification::centredRight);

    g.drawText ("PRESET", presetRow.withWidth (54).withTrimmedLeft (4), juce::Justification::centredLeft);

    if (statusText.isNotEmpty())
    {
        g.setColour (colours::text);
        g.setFont (font (12.0f));
        g.drawFittedText (statusText, statusArea, juce::Justification::centredRight, 1);
    }

    // Panels
    const std::pair<juce::Rectangle<int>, const char*> panels[] = {
        { chordPanel, "NOW PLAYING" }, { padPanel, "CHORD" }, { playPanel, "PLAY" }, { knobPanel, nullptr } };

    for (const auto& [area, title] : panels)
    {
        g.setColour (colours::panel);
        g.fillRoundedRectangle (area.toFloat(), 12.0f);
        g.setColour (colours::edge);
        g.drawRoundedRectangle (area.toFloat().reduced (0.5f), 12.0f, 1.0f);

        if (title != nullptr)
        {
            g.setColour (colours::muted);
            g.setFont (font (11.0f, true));
            g.drawText (title, area.reduced (14, 10).removeFromTop (16), juce::Justification::centredLeft);
        }
    }

    // Chord readout
    auto readout = chordPanel.reduced (14).withTrimmedTop (24);

    if (chordText.isNotEmpty())
    {
        g.setColour (colours::text);
        g.setFont (font (58.0f, true));
        g.drawFittedText (chordText, readout.removeFromTop (110), juce::Justification::centred, 1, 0.5f);
        g.setColour (colours::gold);
        g.setFont (font (15.0f));
        g.drawFittedText (notesText, readout.removeFromTop (44), juce::Justification::centred, 2);
    }
    else
    {
        g.setColour (colours::muted);
        g.setFont (font (22.0f, true));
        g.drawFittedText ("Play a key", readout.removeFromTop (110), juce::Justification::centred, 1);
        g.setFont (font (13.0f));
        g.drawFittedText (lastKeyswitchesOn ? "One key plays a whole chord.\nHold the coloured keys to change it."
                                            : "One key plays a whole chord.\nPick the chord type on the pads.",
                          readout.removeFromTop (44), juce::Justification::centred, 2);
    }
}

void PosyEditor::resized()
{
    auto area = getLocalBounds();

    auto header = area.removeFromTop (60).reduced (16, 14);
    scaleBox.setBounds (header.removeFromRight (150));
    header.removeFromRight (8);
    keyBox.setBounds (header.removeFromRight (64));
    header.removeFromRight (8);
    keyLockButton.setBounds (header.removeFromRight (92));
    header.removeFromRight (28);
    soundBox.setBounds (header.removeFromRight (170));

    area.reduce (16, 0);

    // Preset bar
    {
        presetRow = area.removeFromTop (40).withTrimmedTop (2).withHeight (28);
        auto row = presetRow.withTrimmedLeft (58);

        previousButton.setBounds (row.removeFromLeft (28));
        row.removeFromLeft (4);
        presetBox.setBounds (row.removeFromLeft (250));
        row.removeFromLeft (4);
        nextButton.setBounds (row.removeFromLeft (28));
        row.removeFromLeft (12);
        saveButton.setBounds (row.removeFromLeft (58));
        row.removeFromLeft (6);
        saveAsButton.setBounds (row.removeFromLeft (74));
        row.removeFromLeft (6);
        deleteButton.setBounds (row.removeFromLeft (64));
        statusArea = row.withTrimmedLeft (16);
    }

    auto mainRow = area.removeFromTop (236);
    chordPanel = mainRow.removeFromLeft (270);
    mainRow.removeFromLeft (12);
    playPanel = mainRow.removeFromRight (262);
    mainRow.removeFromRight (12);
    padPanel = mainRow;

    area.removeFromTop (12);
    knobPanel = area.removeFromTop (118);
    area.removeFromTop (12);
    keyboard.setBounds (area.removeFromTop (118));
    keyboard.setKeyWidth ((float) keyboard.getWidth() / 36.0f);

    // Chord pads
    {
        auto grid = padPanel.reduced (14).withTrimmedTop (24);
        const int gap = 10;
        const int padWidth = (grid.getWidth() - 3 * gap) / 4;
        const int padHeight = (grid.getHeight() - gap) / 2;

        for (int i = 0; i < pads.size(); ++i)
            pads[i]->setBounds (grid.getX() + (i % 4) * (padWidth + gap),
                                grid.getY() + (i / 4) * (padHeight + gap),
                                padWidth, padHeight);
    }

    // Play panel
    {
        auto play = playPanel.reduced (14).withTrimmedTop (24);

        auto modeRow = play.removeFromTop (30);
        const int modeWidth = (modeRow.getWidth() - 12) / 3;
        for (int i = 0; i < modeButtons.size(); ++i)
        {
            modeButtons[i]->setBounds (modeRow.removeFromLeft (modeWidth));
            modeRow.removeFromLeft (6);
        }

        play.removeFromTop (10);
        auto detailRow = play.removeFromTop (28);

        auto arpRow = detailRow;
        const int arpWidth = (arpRow.getWidth() - 12) / 3;
        arpPatternBox.setBounds (arpRow.removeFromLeft (arpWidth));
        arpRow.removeFromLeft (6);
        arpRateBox.setBounds (arpRow.removeFromLeft (arpWidth));
        arpRow.removeFromLeft (6);
        arpOctavesBox.setBounds (arpRow);

        if (strumSlider.isVisible())
        {
            strumLabel.setBounds (detailRow.removeFromLeft (76));
            strumSlider.setBounds (detailRow);
        }
        else
        {
            strumLabel.setBounds (detailRow);
        }

        play.removeFromTop (12);
        voicingLabel.setBounds (play.removeFromTop (16));
        auto voicingRow = play.removeFromTop (28);
        voicingModeBox.setBounds (voicingRow.removeFromLeft ((voicingRow.getWidth() - 6) / 2));
        voicingRow.removeFromLeft (6);
        spreadBox.setBounds (voicingRow);

        play.removeFromTop (12);
        auto toggleRow = play.removeFromTop (24);
        bassButton.setBounds (toggleRow.removeFromLeft (toggleRow.getWidth() / 2));
        keyswitchButton.setBounds (toggleRow);
    }

    // Knobs
    {
        auto row = knobPanel.reduced (10, 8);
        const int knobWidth = row.getWidth() / juce::jmax (1, knobs.size());
        for (auto* knob : knobs)
            knob->setBounds (row.removeFromLeft (knobWidth).reduced (6, 0));
    }
}
