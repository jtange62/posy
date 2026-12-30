#include "PluginEditor.h"

namespace
{
    constexpr int editorWidth = 1256;
    constexpr int keyColumnWidth = 304;
    constexpr int editorHeight = 612;

    // Places in the preset list: built-in presets count up from the first number, your own from the second.
    constexpr int factoryItemId = 1;
    constexpr int userItemId = 1001;
    constexpr int genreNoteItemId = 1000;  // progression list: "minor keys only" notes

    juce::Font font (float height, bool bold = false)
    {
        return juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain);
    }

    juce::String utf8 (const std::string& text)
    {
        return juce::String::fromUTF8 (text.c_str());
    }

    /** The rings of the circle of fifths, from the outside in. */
    struct RingShape
    {
        posy::Ring ring;
        posy::Triad triad;
        float inner, outer, fontHeight;
        bool bold;
    };

    constexpr RingShape ringShapes[] = {
        { posy::Ring::Major, posy::Triad::Major, 82.0f, 116.0f, 13.0f, true },
        { posy::Ring::Minor, posy::Triad::Minor, 52.0f, 80.0f, 11.0f, true },
        { posy::Ring::Dim, posy::Triad::Dim, 32.0f, 50.0f, 9.5f, false } };

    /** The triad of the chord being played, from the performer's display word. */
    std::optional<std::pair<int, posy::Triad>> triadOfChord (uint32_t chordBits)
    {
        if ((chordBits & 0x80000000u) == 0)
            return std::nullopt;

        if (const auto triad = posy::triadFromIntervals (chordBits & 0xffffffu))
            return std::pair { (int) ((chordBits >> 24) & 0xfu), *triad };

        return std::nullopt;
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

void PosyKeyboard::setScaleShown (bool shouldShow, int keyRoot, posy::Scale scale)
{
    scaleShown = shouldShow;
    scaleRoot = keyRoot;
    scaleSteps = posy::scaleIntervals (scale);
    repaint();
}

std::optional<juce::Colour> PosyKeyboard::scaleDot (int note) const
{
    const int aboveTonic = ((note - scaleRoot) % 12 + 12) % 12;

    if (! scaleShown || std::find (scaleSteps.begin(), scaleSteps.end(), aboveTonic) == scaleSteps.end())
        return std::nullopt;

    return aboveTonic == 0 ? colours::coral : colours::teal.interpolatedWith (colours::background, 0.15f);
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

    if (const auto dot = scaleDot (note); dot.has_value() && keyswitch < 0)
    {
        g.setColour (*dot);
        g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre ({ area.getCentreX() - 0.5f, area.getBottom() - 24.0f }));
    }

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

    if (const auto dot = scaleDot (note); dot.has_value() && ! unused)
    {
        g.setColour (*dot);
        g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre ({ area.getCentreX(), area.getBottom() - 9.0f }));
    }
}

//==============================================================================
void CircleOfFifths::setKey (int newKeyRoot, posy::Scale newScale, int newProgression)
{
    keyRoot = newKeyRoot;
    scale = newScale;
    progression = newProgression;
    repaint();
}

void CircleOfFifths::setSounding (uint32_t chordBits)
{
    std::optional<posy::CirclePlace> place;
    if (const auto chord = triadOfChord (chordBits))
        place = posy::circlePlace (chord->first, chord->second);

    if (! (place == sounding))
    {
        sounding = place;
        repaint();
    }
}

std::optional<posy::CirclePlace> CircleOfFifths::placeAt (juce::Point<float> point) const
{
    const auto offset = point - getLocalBounds().toFloat().getCentre();
    const float radius = offset.getDistanceFromOrigin();

    for (const auto& shape : ringShapes)
    {
        if (radius >= shape.inner && radius <= shape.outer)
        {
            // Clockwise from twelve o'clock, in twelfths of a turn.
            const float turn = std::atan2 (offset.x, -offset.y) / juce::MathConstants<float>::twoPi;
            return posy::CirclePlace { shape.ring, ((juce::roundToInt (turn * 12.0f) % 12) + 12) % 12 };
        }
    }

    return std::nullopt;
}

void CircleOfFifths::paint (juce::Graphics& g)
{
    const auto centre = getLocalBounds().toFloat().getCentre();
    const auto place = [] (const posy::KeyChord& chord) { return posy::circlePlace (chord.root, chord.triad); };
    const auto contains = [] (const std::vector<posy::CirclePlace>& places, posy::CirclePlace p)
    {
        return std::find (places.begin(), places.end(), p) != places.end();
    };

    // What lights up: the chords of the key, those in the chosen progression, the tonic, and what is sounding.
    const auto inKey = posy::chordsInKey (keyRoot, scale);
    const auto tonic = place (inKey[0]);
    std::vector<posy::CirclePlace> fits, inProgression;

    for (const auto& chord : inKey)
        if (const auto p = place (chord))
            fits.push_back (*p);

    if (progression >= 0 && progression < (int) posy::progressions().size())
        for (const auto& chord : posy::progressionChords (posy::progressions()[(size_t) progression], keyRoot, scale))
            if (const auto p = place (chord))
                inProgression.push_back (*p);

    for (const auto& shape : ringShapes)
    {
        const float middle = (shape.inner + shape.outer) * 0.5f;
        const float halfSweep = juce::MathConstants<float>::pi / 12.0f - 1.0f / middle;  // leaves a small gap between neighbours

        for (int position = 0; position < 12; ++position)
        {
            const posy::CirclePlace here { shape.ring, position };
            const bool lit = contains (fits, here);
            auto fill = colours::pad;
            auto text = colours::muted;

            if (sounding == here)                    { fill = colours::gold;  text = colours::background; }
            else if (tonic == here)                  { fill = colours::coral; text = colours::background; }
            else if (contains (inProgression, here)) { fill = colours::teal;  text = colours::background; }
            else if (lit)                            { fill = colours::pad.interpolatedWith (colours::teal, 0.38f); text = colours::text; }
            else if (shape.ring == posy::Ring::Dim)  { fill = colours::panel.interpolatedWith (colours::pad, 0.55f); }

            if (hovered == here && shape.ring != posy::Ring::Dim)
                fill = fill.brighter (0.12f);

            const float angle = (float) position * juce::MathConstants<float>::twoPi / 12.0f;
            juce::Path arc;
            arc.addCentredArc (centre.x, centre.y, middle, middle, 0.0f, angle - halfSweep, angle + halfSweep, true);
            g.setColour (fill);
            g.strokePath (arc, juce::PathStrokeType (shape.outer - shape.inner));

            // The diminished ring is small, so it only names the chords that matter.
            if (shape.ring != posy::Ring::Dim || lit || sounding == here)
            {
                const auto at = centre + juce::Point<float> (std::sin (angle), -std::cos (angle)) * middle;
                g.setColour (text);
                g.setFont (font (shape.fontHeight, shape.bold));
                g.drawText (utf8 (posy::triadName (posy::circleRoot (shape.ring, position), shape.triad)),
                            juce::Rectangle<float> (44.0f, 18.0f).withCentre (at), juce::Justification::centred, false);
            }
        }
    }
}

void CircleOfFifths::setHovered (std::optional<posy::CirclePlace> place)
{
    if (place.has_value() && place->ring == posy::Ring::Dim)
        place.reset();

    if (! (place == hovered))
    {
        hovered = place;
        setMouseCursor (hovered.has_value() ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void CircleOfFifths::mouseMove (const juce::MouseEvent& event)  { setHovered (placeAt (event.position)); }
void CircleOfFifths::mouseExit (const juce::MouseEvent&)        { setHovered (std::nullopt); }

void CircleOfFifths::mouseUp (const juce::MouseEvent& event)
{
    const auto place = placeAt (event.position);

    if (place.has_value() && place->ring != posy::Ring::Dim && event.mouseWasClicked() && onKeyChosen != nullptr)
        onKeyChosen (posy::circleRoot (place->ring, place->position), place->ring == posy::Ring::Minor);
}

//==============================================================================
void KeyChordStrip::setKey (int keyRoot, posy::Scale scale, int newProgression)
{
    chords = posy::chordsInKey (keyRoot, scale);
    progression = newProgression;
    repaint();
}

void KeyChordStrip::setSounding (uint32_t chordBits)
{
    const auto chord = triadOfChord (chordBits);
    const int root = chord.has_value() ? chord->first : -1;
    const auto triad = chord.has_value() ? chord->second : posy::Triad::Major;

    if (root != soundingRoot || triad != soundingTriad)
    {
        soundingRoot = root;
        soundingTriad = triad;
        repaint();
    }
}

juce::Rectangle<float> KeyChordStrip::cell (int index) const
{
    const float gap = 4.0f;
    const float width = ((float) getWidth() - 6.0f * gap) / 7.0f;
    return { (float) index * (width + gap), 0.0f, width, (float) getHeight() };
}

int KeyChordStrip::indexAt (juce::Point<float> point) const
{
    for (int i = 0; i < 7; ++i)
        if (cell (i).contains (point))
            return i;
    return -1;
}

void KeyChordStrip::paint (juce::Graphics& g)
{
    const auto& all = posy::progressions();
    const posy::Progression* chosen = progression >= 0 && progression < (int) all.size() ? &all[(size_t) progression] : nullptr;

    for (int i = 0; i < 7; ++i)
    {
        const auto& chord = chords[(size_t) i];
        const auto area = cell (i);
        const bool lit = chord.root == soundingRoot && chord.triad == soundingTriad;
        const bool used = chosen != nullptr && std::find (chosen->degrees, chosen->degrees + chosen->numDegrees, i) != chosen->degrees + chosen->numDegrees;

        g.setColour (lit ? colours::gold : i == hovered ? colours::pad.brighter (0.1f) : colours::pad);
        g.fillRoundedRectangle (area, 7.0f);

        // A teal outline marks the chords of the chosen progression.
        if (used && ! lit)
        {
            g.setColour (colours::teal);
            g.drawRoundedRectangle (area.reduced (0.75f), 7.0f, 1.5f);
        }

        g.setColour (lit ? colours::background.interpolatedWith (colours::gold, 0.3f) : colours::muted);
        g.setFont (font (10.0f));
        g.drawText (utf8 (chord.numeral()), area.withHeight (14.0f).translated (0.0f, 5.0f), juce::Justification::centred, false);
        g.setColour (lit ? colours::background : colours::text);
        g.setFont (font (12.5f, true));
        g.drawText (utf8 (chord.name()), area.withTrimmedTop (19.0f).withHeight (18.0f), juce::Justification::centred, false);
    }
}

void KeyChordStrip::mouseDown (const juce::MouseEvent& event)
{
    release();

    if (const int index = indexAt (event.position); index >= 0)
    {
        heldNote = chords[(size_t) index].note;
        if (onKey != nullptr)
            onKey (heldNote, true);
    }
}

void KeyChordStrip::mouseUp (const juce::MouseEvent&)  { release(); }

void KeyChordStrip::release()
{
    if (const int note = std::exchange (heldNote, -1); note >= 0 && onKey != nullptr)
        onKey (note, false);
}

void KeyChordStrip::mouseMove (const juce::MouseEvent& event)
{
    if (const int index = indexAt (event.position); index != hovered)
    {
        hovered = index;
        repaint();
    }
}

void KeyChordStrip::mouseExit (const juce::MouseEvent&)
{
    hovered = -1;
    repaint();
}

//==============================================================================
void PlayButton::setWaiting (bool shouldWait)
{
    if (waiting != shouldWait)
    {
        waiting = shouldWait;
        setTooltip (waiting ? "Waiting for your DAW to play. Click to switch the progression off." : juce::String());
        repaint();
    }
}

void PlayButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    const bool playing = getToggleState();
    const bool outlined = playing && waiting;
    auto fill = playing && ! waiting ? colours::coral : colours::pad;
    if (down)                       fill = fill.darker (0.12f);
    else if (over && isEnabled())   fill = fill.brighter (0.1f);

    const auto area = getLocalBounds().toFloat();
    g.setColour (fill);
    g.fillRoundedRectangle (area.reduced (0.5f), 7.0f);

    if (outlined)
    {
        g.setColour (colours::coral);
        g.drawRoundedRectangle (area.reduced (1.25f), 6.5f, 1.5f);
    }

    const auto centre = area.getCentre();
    g.setColour (outlined ? colours::coral : playing ? colours::background : isEnabled() ? colours::text : colours::muted.darker (0.35f));

    if (playing)
    {
        g.fillRoundedRectangle (juce::Rectangle<float> (10.0f, 10.0f).withCentre (centre), 1.5f);
    }
    else
    {
        juce::Path triangle;
        triangle.addTriangle (centre.x - 4.0f, centre.y - 6.5f, centre.x - 4.0f, centre.y + 6.5f, centre.x + 7.0f, centre.y);
        g.fillPath (triangle);
    }
}

//==============================================================================
void HoldButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    const bool enabled = isEnabled();
    const auto area = getLocalBounds().toFloat();

    g.setColour (down ? colours::coral : over && enabled ? colours::pad.brighter (0.1f) : colours::pad);
    g.fillRoundedRectangle (area.reduced (0.5f), 7.0f);

    // A small play triangle, and what to do with it.
    const auto faded = colours::muted.darker (0.35f);
    const juce::Point<float> tip (area.getCentreX(), 9.5f);
    juce::Path triangle;
    triangle.addTriangle (tip.x - 3.0f, tip.y - 4.5f, tip.x - 3.0f, tip.y + 4.5f, tip.x + 4.5f, tip.y);
    g.setColour (down ? colours::background : enabled ? colours::teal : faded);
    g.fillPath (triangle);

    g.setColour (down ? colours::background : enabled ? colours::text : faded);
    g.setFont (font (9.5f, true));
    g.drawText ("HOLD", getLocalBounds().withTrimmedTop (14), juce::Justification::centred, false);
}

//==============================================================================
MidiDragHandle::MidiDragHandle()
{
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    setTooltip ("Drag onto a track in your DAW to drop these chords there as a MIDI clip. Click to show the file.");
}

void MidiDragHandle::paint (juce::Graphics& g)
{
    const bool enabled = isEnabled();
    const auto area = getLocalBounds().toFloat();

    g.setColour (enabled && isMouseOver() ? colours::pad.brighter (0.1f) : colours::pad);
    g.fillRoundedRectangle (area.reduced (0.5f), 7.0f);

    // A grip, and what it holds.
    g.setColour (enabled ? colours::teal : colours::muted.darker (0.35f));
    for (int row = 0; row < 2; ++row)
        for (int column = -1; column <= 1; ++column)
            g.fillEllipse (juce::Rectangle<float> (2.4f, 2.4f).withCentre ({ area.getCentreX() + (float) column * 5.0f, 7.0f + (float) row * 4.5f }));

    g.setColour (enabled ? colours::text : colours::muted.darker (0.35f));
    g.setFont (font (9.5f, true));
    g.drawText ("MIDI", getLocalBounds().withTrimmedTop (14), juce::Justification::centred, false);
}

void MidiDragHandle::mouseDown (const juce::MouseEvent&)
{
    dragging = false;
}

void MidiDragHandle::mouseUp (const juce::MouseEvent& e)
{
    // A plain click shows the file, for dragging from there or keeping.
    if (dragging || ! isEnabled() || onFileNeeded == nullptr || e.mouseWasDraggedSinceMouseDown() || ! contains (e.getPosition()))
        return;

    const auto file = onFileNeeded();
    if (file.existsAsFile())
        file.revealToUser();
}

void MidiDragHandle::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging || ! isEnabled() || onFileNeeded == nullptr || e.getDistanceFromDragStart() < 4)
        return;

    const auto file = onFileNeeded();
    if (! file.existsAsFile())
        return;

    // Hands the file to the system, so it can be dropped on a track like any file.
    dragging = true;
    juce::Component::SafePointer<MidiDragHandle> safe (this);
    juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this, [safe]
    {
        if (safe != nullptr)
            safe->dragging = false;
    });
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
    presetFolder = processor.presetFolder;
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

    // The key: circle of fifths, the chords of the key, and progressions.
    circle.setComponentID ("circle");
    circle.onKeyChosen = [this] (int keyRoot, bool minor)
    {
        // Picking a key here also turns key lock on, so the keys play its chords.
        setParameter (ids::keyRoot, (float) keyRoot);
        setParameter (ids::scale, minor ? 1.0f : 0.0f);
        setParameter (ids::keyLock, 1.0f);
    };
    keyChords.setComponentID ("keyChords");
    keyChords.onKey = [this] (int note, bool down)
    {
        if (down)
        {
            setParameter (ids::keyLock, 1.0f);
            processor.keyboardState.noteOn (1, note, 0.75f);
        }
        else
        {
            processor.keyboardState.noteOff (1, note, 0.0f);
        }
    };
    progressionBox.setComponentID ("progressionList");
    progressionBox.onChange = [this]
    {
        const int id = progressionBox.getSelectedId();
        processor.setProgression (id >= 2 && id < genreNoteItemId ? id - 2 : -1);
    };
    playButton.setComponentID ("progressionPlay");
    playButton.onClick = [this]
    {
        const bool shouldPlay = ! processor.isProgressionPlaying();
        if (shouldPlay)
            setParameter (ids::keyLock, 1.0f);  // a progression is its key's own chords
        processor.setProgressionPlaying (shouldPlay);
    };

    // Hold to play: the progression plays from its first chord while this is down.
    holdButton.setComponentID ("progressionHold");
    holdButton.setTooltip ("Hold to play the progression. Let go to stop.");
    holdButton.onStateChange = [this]
    {
        if (const bool down = holdButton.isDown(); down != holdDown)
        {
            holdDown = down;
            if (down)
                setParameter (ids::keyLock, 1.0f);  // a progression is its key's own chords
            processor.setProgressionPlaying (down, true);
        }
    };

    // The rhythm the progression is played in, by group.
    rhythmBox.setComponentID ("rhythmList");
    {
        const auto& allRhythms = posy::rhythms();
        for (const char* group : posy::rhythmGroups())
        {
            rhythmBox.addSectionHeading (group);
            for (size_t i = 0; i < allRhythms.size(); ++i)
                if (juce::String (allRhythms[i].group) == group)
                    rhythmBox.addItem (allRhythms[i].name, (int) i + 1);
        }
    }
    rhythmBox.setTooltip ("When in the bar the progression strikes its chords");
    rhythmBox.onChange = [this] { processor.setRhythm (rhythmBox.getSelectedId() - 1); };
    addAndMakeVisible (rhythmBox);

    midiDrag.setComponentID ("progressionMidi");
    midiFolder = posy::userMidiFolder();
    midiDrag.onFileNeeded = [this] { return processor.writeProgressionMidi (midiFolder); };

    for (auto* component : std::initializer_list<juce::Component*> { &circle, &keyChords, &progressionBox, &playButton, &holdButton, &midiDrag })
        addAndMakeVisible (component);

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

    // MAP mode. Mappings made elsewhere, such as in the standalone app, are picked up here.
    processor.reloadMappings();
    refreshTypingKeys();
    setWantsKeyboardFocus (true);

    mapButton.setComponentID ("mapMode");
    mapButton.setTooltip ("Map pads, knobs and typing keys to Posy's controls.");
    mapButton.setClickingTogglesState (true);
    mapButton.setColour (juce::TextButton::buttonOnColourId, colours::coral);
    mapButton.setColour (juce::TextButton::textColourOnId, colours::background);
    mapButton.onClick = [this] { setMapMode (mapButton.getToggleState()); };
    addAndMakeVisible (mapButton);

    mapOverlay.boundsOf = [this] (int target) { return mapTargetBounds (target); };
    mapOverlay.textOf = [this] (int target) { return mapTargetText (target); };
    mapOverlay.onChosen = [this] (int target) { chooseMapTarget (target); };
    mapOverlay.onCleared = [this] (int target)
    {
        processor.clearMapping (target);
        refreshTypingKeys();
        mapOverlay.repaint();
    };
    mapOverlay.setComponentID ("mapOverlay");
    addChildComponent (mapOverlay);

    // Children created before the look-and-feel was set need to pick it up.
    sendLookAndFeelChange();

    // The window can be dragged larger or smaller, keeping its shape; it opens at the size it had last.
    // (Read first: setting the limits resizes the window, which stores a new size.)
    const float scale = processor.editorScale();
    setResizable (true, true);
    setResizeLimits (editorWidth * 3 / 5, editorHeight * 3 / 5, editorWidth * 2, editorHeight * 2);
    getConstrainer()->setFixedAspectRatio ((double) editorWidth / (double) editorHeight);
    setSize (juce::roundToInt ((float) editorWidth * scale), juce::roundToInt ((float) editorHeight * scale));
    timerCallback();
    startTimerHz (30);
}

//==============================================================================
// The chords of the chosen progression: hold one to hear it.
juce::Rectangle<float> PosyEditor::stepCell (int index) const
{
    const int count = juce::jmax (1, stepNames.size());
    const int perRow = count <= 6 ? count : (count + 1) / 2;
    const float gap = 4.0f;
    const float width = ((float) stepsArea.getWidth() - (float) (perRow - 1) * gap) / (float) perRow;
    const bool twoRows = count > perRow;
    const float height = twoRows ? 18.0f : 30.0f;
    const float top = (float) stepsArea.getY() + (twoRows ? 0.0f : ((float) stepsArea.getHeight() - height) * 0.5f);

    return { (float) stepsArea.getX() + (float) (index % perRow) * (width + gap),
             top + (float) (index / perRow) * (height + 4.0f), width, height };
}

int PosyEditor::stepAt (juce::Point<float> point) const
{
    for (int i = 0; i < stepNames.size(); ++i)
        if (stepCell (i).contains (point))
            return i;
    return -1;
}

void PosyEditor::pressStep (int index)
{
    releaseStep();

    if (index < 0 || index >= (int) stepKeys.size())
        return;

    // A progression is its key's own chords.
    setParameter (ids::keyLock, 1.0f);
    heldStep = index;
    processor.auditionChord (stepKeys[(size_t) index].note, stepKeys[(size_t) index].extensions);
    repaintArea (progressionPanel);
}

void PosyEditor::releaseStep()
{
    if (std::exchange (heldStep, -1) >= 0)
    {
        processor.releaseAudition();
        repaintArea (progressionPanel);
    }
}

void PosyEditor::setHoveredStep (int index)
{
    if (index != hoveredStep)
    {
        hoveredStep = index;
        setMouseCursor (index >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        repaintArea (progressionPanel);
    }
}

void PosyEditor::repaintArea (juce::Rectangle<int> area)
{
    repaint (area.toFloat().transformedBy (layout).getSmallestIntegerContainer().expanded (1));
}

juce::Point<float> PosyEditor::inLayout (juce::Point<float> inWindow) const
{
    return inWindow.transformedBy (layout.inverted());
}

//==============================================================================
// MAP mode.
namespace
{
    /** A typing key as the mappings know it, or 0 if it is not one that can be mapped. */
    int mapKeyCodeOf (const juce::KeyPress& key)
    {
        if (key.getModifiers().isCtrlDown() || key.getModifiers().isAltDown() || key.getModifiers().isCommandDown())
            return 0;

        const int code = key.getKeyCode();

        for (int i = 0; i < 12; ++i)
            if (code == juce::KeyPress::F1Key + i)
                return posy::mapKeyF1 + i;

        const int upper = code >= 'a' && code <= 'z' ? code - 'a' + 'A' : code;
        return (upper >= 'A' && upper <= 'Z') || (upper >= '0' && upper <= '9') ? upper : 0;
    }

    /** The other way: the code JUCE knows a mapped key by. */
    int juceKeyCodeOf (int mapKeyCode)
    {
        return mapKeyCode >= posy::mapKeyF1 ? juce::KeyPress::F1Key + (mapKeyCode - posy::mapKeyF1) : mapKeyCode;
    }
}

void MapOverlay::setChosen (int target)
{
    if (target != chosenTarget)
    {
        chosenTarget = target;
        repaint();
    }
}

int MapOverlay::targetAt (juce::Point<int> point) const
{
    if (boundsOf != nullptr)
        for (int target = 0; target < posy::maptarget::count; ++target)
            if (boundsOf (target).contains (point))
                return target;

    return -1;
}

// Only the marked controls take clicks; everything else works as usual.
bool MapOverlay::hitTest (int x, int y)   { return targetAt ({ x, y }) >= 0; }

void MapOverlay::mouseDown (const juce::MouseEvent& event)
{
    const int target = targetAt (event.getPosition());
    if (target < 0)
        return;

    if (event.mods.isPopupMenu())
    {
        if (onCleared != nullptr)
            onCleared (target);
    }
    else if (onChosen != nullptr)
    {
        onChosen (target == chosenTarget ? -1 : target);
    }
}

void MapOverlay::paint (juce::Graphics& g)
{
    if (boundsOf == nullptr || textOf == nullptr)
        return;

    for (int target = 0; target < posy::maptarget::count; ++target)
    {
        const auto area = boundsOf (target).toFloat();
        if (area.isEmpty())
            continue;

        const bool isChosen = target == chosenTarget;
        const auto colour = isChosen ? colours::coral : colours::teal;
        g.setColour (colour.withAlpha (isChosen ? 0.4f : 0.22f));
        g.fillRoundedRectangle (area, 6.0f);
        g.setColour (colour.withAlpha (isChosen ? 1.0f : 0.75f));
        g.drawRoundedRectangle (area.reduced (0.75f), 6.0f, isChosen ? 2.0f : 1.5f);
    }

    // What each is mapped to, on a tag across its top edge.
    const auto tagFont = font (10.5f, true);
    g.setFont (tagFont);

    for (int target = 0; target < posy::maptarget::count; ++target)
    {
        const auto area = boundsOf (target);
        const bool isChosen = target == chosenTarget;
        auto text = textOf (target);

        if (area.isEmpty() || (text.isEmpty() && ! isChosen))
            continue;

        if (text.isEmpty())
            text = "?";

        const int width = juce::GlyphArrangement::getStringWidthInt (tagFont, text) + 10;
        const auto tag = juce::Rectangle<int> (width, 16).withCentre ({ area.getCentreX(), area.getY() + 2 })
                             .constrainedWithin (getLocalBounds().reduced (2)).toFloat();

        g.setColour (isChosen ? colours::coral : colours::background);
        g.fillRoundedRectangle (tag, 4.0f);
        g.setColour (isChosen ? colours::coral : colours::teal);
        g.drawRoundedRectangle (tag.reduced (0.5f), 4.0f, 1.0f);
        g.setColour (isChosen ? colours::background : colours::teal);
        g.drawText (text, tag, juce::Justification::centred, false);
    }

    const char* hint = chosenTarget < 0                              ? "Click a marked control to map it.  Esc when done."
                     : posy::maptarget::isKnob (chosenTarget)        ? "Turn a knob on your controller.  Delete clears it."
                                                                     : "Press a pad or type a key.  Delete clears it.";
    g.setColour (colours::coral);
    g.setFont (font (12.5f, true));
    g.drawFittedText (hint, hintArea, juce::Justification::centredRight, 1);
}

void PosyEditor::setMapMode (bool shouldMap)
{
    if (shouldMap == mapMode)
        return;

    mapMode = shouldMap;
    mapButton.setToggleState (shouldMap, juce::dontSendNotification);
    releaseMappedKeys();
    releaseStep();
    chooseMapTarget (-1);
    mapOverlay.setVisible (shouldMap);

    if (shouldMap)
    {
        mapOverlay.toFront (false);
        mapOverlay.grabKeyboardFocus();
    }

    repaintArea (statusArea);
}

void PosyEditor::chooseMapTarget (int target)
{
    target = mapMode && target >= 0 && target < posy::maptarget::count ? target : -1;
    mapOverlay.setChosen (target);
    processor.setLearnTarget (target);

    if (target >= 0)
        mapOverlay.grabKeyboardFocus();
}

juce::Rectangle<int> PosyEditor::mapTargetBounds (int target) const
{
    using namespace posy::maptarget;

    if (target == play)            return playButton.getBounds();
    if (target == hold)            return holdButton.getBounds();
    if (isStep (target))           return target - firstStep < (int) stepKeys.size() ? stepCell (target - firstStep).toNearestInt() : juce::Rectangle<int>();
    if (isChord (target))          return keyChords.cell (target - firstChord).toNearestInt() + keyChords.getPosition();
    if (target >= firstPad && target < firstPad + numPads)     return pads[target - firstPad]->getBounds();
    if (target >= firstMode && target < firstMode + numModes)  return modeButtons[target - firstMode]->getBounds();
    if (target == presetPrevious)  return previousButton.getBounds();
    if (target == presetNext)      return nextButton.getBounds();
    if (isKnob (target))           return knobs[target - firstKnob]->getBounds();
    return {};
}

juce::String PosyEditor::mapTargetText (int target) const
{
    juce::StringArray parts;

    if (const auto source = processor.mappings().midi (target); source.kind == posy::MapSource::note)
        parts.add (posy::noteName (source.number));
    else if (source.kind == posy::MapSource::cc)
        parts.add ("CC " + juce::String (source.number));

    if (const auto source = processor.mappings().key (target); source.kind == posy::MapSource::key)
        parts.add (posy::mapKeyName (source.number));

    return parts.joinIntoString (" / ");
}

/** A pad pressed or a knob turned while a control was chosen: that is its mapping now. */
void PosyEditor::takeLearnedMapping()
{
    const auto source = processor.takeLearned();
    const int target = mapOverlay.chosen();

    if (source.kind != posy::MapSource::none && target >= 0 && processor.mappings().midi (target) != source)
    {
        processor.setMapping (target, source);
        mapOverlay.repaint();
    }
}

/** The on-screen keyboard plays from the typing keys too; a mapped key is taken from it. */
void PosyEditor::refreshTypingKeys()
{
    static const char keys[] = "awsedftgyhujkolp;";
    keyboard.clearKeyMappings();

    for (int i = 0; keys[i] != 0; ++i)
        if (processor.mappings().targetForKey (juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) keys[i])) < 0)
            keyboard.setKeyPressForNote ({ keys[i], 0, 0 }, i);
}

void PosyEditor::releaseMappedKeys()
{
    for (const auto& [code, target] : std::exchange (mappedKeysDown, {}))
        processor.triggerMapped (target, false);
}

bool PosyEditor::keyPressed (const juce::KeyPress& key)
{
    const int code = mapKeyCodeOf (key);

    if (mapMode)
    {
        const int target = mapOverlay.chosen();

        if (key == juce::KeyPress::escapeKey)
        {
            setMapMode (false);
            return true;
        }

        if (target >= 0 && (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey))
        {
            processor.clearMapping (target);
            refreshTypingKeys();
            mapOverlay.repaint();
            return true;
        }

        if (target >= 0 && code != 0 && ! posy::maptarget::isKnob (target))
        {
            processor.setMapping (target, { posy::MapSource::key, code });
            refreshTypingKeys();
            mapOverlay.repaint();
            return true;
        }

        return false;   // anything else, Space above all, is the host's
    }

    if (const int target = code != 0 ? processor.mappings().targetForKey (code) : -1; target >= 0)
    {
        // A key that is held down repeats; only its first press counts.
        if (std::none_of (mappedKeysDown.begin(), mappedKeysDown.end(), [code] (const auto& held) { return held.first == code; }))
        {
            mappedKeysDown.emplace_back (code, target);
            processor.triggerMapped (target, true);
        }

        return true;
    }

    return false;
}

bool PosyEditor::keyStateChanged (bool)
{
    for (size_t i = mappedKeysDown.size(); i-- > 0;)
    {
        if (! juce::KeyPress::isKeyCurrentlyDown (juceKeyCodeOf (mappedKeysDown[i].first)))
        {
            processor.triggerMapped (mappedKeysDown[i].second, false);
            mappedKeysDown.erase (mappedKeysDown.begin() + (std::ptrdiff_t) i);
        }
    }

    return false;
}

void PosyEditor::mouseDown (const juce::MouseEvent& event)  { pressStep (stepAt (inLayout (event.position))); }
void PosyEditor::mouseUp (const juce::MouseEvent&)          { releaseStep(); }
void PosyEditor::mouseMove (const juce::MouseEvent& event)  { setHoveredStep (stepAt (inLayout (event.position))); }
void PosyEditor::mouseExit (const juce::MouseEvent&)        { setHoveredStep (-1); }

PosyEditor::~PosyEditor()
{
    stopTimer();
    releaseMappedKeys();
    processor.setLearnTarget (-1);
    releaseStep();
    if (holdDown)
        processor.setProgressionPlaying (false);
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
void PosyEditor::setParameter (const char* paramId, float value)
{
    if (auto* parameter = processor.apvts.getParameter (paramId))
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

/** Keeps the circle, the chords of the key and the progression controls in step with the settings. */
void PosyEditor::updateKeySection (uint32_t chordBits, bool chordChanged)
{
    const auto raw = [this] (const char* id) { return processor.apvts.getRawParameterValue (id)->load(); };
    const int keyRoot = juce::roundToInt (raw (ids::keyRoot));
    const int scaleIndex = juce::roundToInt (raw (ids::scale));
    const auto scale = (posy::Scale) scaleIndex;
    const bool keyLock = raw (ids::keyLock) > 0.5f;
    const auto& all = posy::progressions();

    // Major keys and minor keys have their own progressions.
    int chosen = processor.progression();
    if (chosen >= 0 && all[(size_t) chosen].minor != posy::isMinorScale (scale))
    {
        processor.setProgression (-1);
        chosen = -1;
    }

    const bool playing = processor.isProgressionPlaying();
    const bool waiting = playing && processor.isWaitingForHost();
    const int step = playing ? processor.progressionStep() : -1;
    const bool keyChanged = firstUpdate || keyRoot != lastKeyRoot || scaleIndex != lastScale;

    if (keyChanged || chosen != lastProgression)
    {
        if (firstUpdate || scaleIndex != lastScale)
        {
            // The list shows each progression in the numerals of this scale, by genre.
            const bool minor = posy::isMinorScale (scale);
            const auto& genres = posy::progressionGenres();
            progressionBox.clear (juce::dontSendNotification);
            progressionBox.addItem ("No progression", 1);

            for (size_t genre = 0; genre < genres.size(); ++genre)
            {
                progressionBox.addSectionHeading (genres[genre]);
                int listed = 0;

                for (size_t i = 0; i < all.size(); ++i)
                {
                    if (all[i].minor == minor && juce::String (all[i].genre) == genres[genre])
                    {
                        progressionBox.addItem (utf8 (posy::progressionLabel (all[i], scale)), (int) i + 2);
                        ++listed;
                    }
                }

                if (listed == 0)
                {
                    // Say why a genre is empty rather than leave it out.
                    const int id = genreNoteItemId + (int) genre;
                    progressionBox.addItem (minor ? "Major keys only" : "Minor keys only", id);
                    progressionBox.setItemEnabled (id, false);
                }
            }
        }

        progressionBox.setSelectedId (chosen >= 0 ? chosen + 2 : 1, juce::dontSendNotification);
        playButton.setEnabled (chosen >= 0);
        holdButton.setEnabled (chosen >= 0);
        midiDrag.setEnabled (chosen >= 0);
        circle.setKey (keyRoot, scale, chosen);
        keyChords.setKey (keyRoot, scale, chosen);

        releaseStep();
        stepNames.clear();
        stepKeys.clear();
        if (chosen >= 0)
        {
            for (const auto& chord : posy::progressionChords (all[(size_t) chosen], keyRoot, scale))
                stepNames.add (utf8 (chord.name()));

            posy::ProgressionStep keys[posy::Progression::maxSteps];
            const int count = posy::progressionSteps (all[(size_t) chosen], keyRoot, scale, keys);
            stepKeys.assign (keys, keys + count);
        }

        keyText = juce::String (posy::pitchClassName (keyRoot)) + " " + scaleBox.getItemText (scaleIndex).toLowerCase();
        repaintArea (keyPanel);
        repaintArea (progressionPanel);
    }

    if (keyChanged || keyLock != lastKeyLock)
        keyboard.setScaleShown (keyLock, keyRoot, scale);

    const int rhythm = processor.rhythm();
    if (firstUpdate || rhythm != lastRhythm)
    {
        rhythmBox.setSelectedId (rhythm + 1, juce::dontSendNotification);
        repaintArea (progressionPanel);
    }
    lastRhythm = rhythm;

    if (firstUpdate || playing != lastPlaying || waiting != lastWaiting || step != lastStep)
    {
        playButton.setToggleState (playing, juce::dontSendNotification);
        playButton.setWaiting (waiting);
        repaintArea (progressionPanel);
    }

    if (chordChanged)
    {
        circle.setSounding (chordBits);
        keyChords.setSounding (chordBits);
    }

    lastKeyRoot = keyRoot;
    lastScale = scaleIndex;
    lastKeyLock = keyLock;
    lastProgression = chosen;
    lastPlaying = playing;
    lastWaiting = waiting;
    lastStep = step;
}

//==============================================================================
void PosyEditor::setPresetFolder (const juce::File& folder)
{
    presetFolder = folder;
    processor.presetFolder = folder;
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
    processor.stepPreset (direction);
    reloadUserPresets();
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
    repaintArea (statusArea);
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
        repaintArea (chordPanel);
    }

    const bool chordChanged = firstUpdate || chordBits != lastChord;
    updateKeySection (chordBits, chordChanged);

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
        repaintArea (chordPanel);
    }

    if (firstUpdate || keyswitches != lastKeyswitches)
    {
        lastKeyswitches = keyswitches;
        for (int i = 0; i < pads.size(); ++i)
            pads[i]->setHeld (((keyswitches >> i) & 1u) != 0);
    }

    // The star after the preset name follows the controls.
    refreshPresetControls();

    // A chord of the progression held from a mapped pad lights its pill.
    if (const int mappedStep = processor.mappedStep(); mappedStep != lastMappedStep)
    {
        lastMappedStep = mappedStep;
        repaintArea (progressionPanel);
    }

    if (mapMode)
    {
        takeLearnedMapping();

        // The controls it marks can change: the progression's chords come and go.
        if (const int shown = (int) stepKeys.size(); shown != lastMapSteps)
        {
            lastMapSteps = shown;
            mapOverlay.repaint();
        }
    }

    // A typing key let go while the window was not looking (it lost the keyboard) is let go here.
    if (! mappedKeysDown.empty())
        keyStateChanged (false);

    if (statusText.isNotEmpty() && juce::Time::getMillisecondCounter() - statusTime > 6000)
    {
        statusText.clear();
        repaintArea (statusArea);
    }

    firstUpdate = false;
}

void PosyEditor::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);
    g.addTransform (layout);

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

    if (statusText.isNotEmpty() && ! mapMode)   // MAP mode writes its own hint there
    {
        g.setColour (colours::text);
        g.setFont (font (12.0f));
        g.drawFittedText (statusText, statusArea, juce::Justification::centredRight, 1);
    }

    // Panels
    const std::pair<juce::Rectangle<int>, const char*> panels[] = {
        { chordPanel, "NOW PLAYING" }, { padPanel, "CHORD" }, { playPanel, "PLAY" }, { knobPanel, nullptr },
        { keyPanel, "KEY" }, { progressionPanel, "CHORDS IN KEY" } };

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

    // The key's name, and the chords of the chosen progression with the one playing lit.
    g.setColour (colours::text);
    g.setFont (font (12.0f));
    g.drawText (keyText, keyPanel.reduced (14, 10).removeFromTop (16), juce::Justification::centredRight);

    if (stepNames.isEmpty())
    {
        g.setColour (colours::muted);
        g.setFont (font (12.0f));
        g.drawFittedText ("Pick a progression to hear it in this key,\none chord to a bar.", stepsArea,
                          juce::Justification::centred, 2);
    }
    else
    {
        // One row of full-height chips, or two shorter rows for the long progressions.
        // Hold one to hear it.
        const bool twoRows = stepCell (0).getHeight() < 30.0f;
        const auto plain = colours::pad.interpolatedWith (colours::teal, 0.38f);

        for (int i = 0; i < stepNames.size(); ++i)
        {
            const auto cell = stepCell (i);
            const bool current = heldStep >= 0 ? i == heldStep : lastMappedStep >= 0 ? i == lastMappedStep : lastPlaying && i == lastStep;

            g.setColour (current ? colours::gold : i == hoveredStep ? plain.brighter (0.12f) : plain);
            g.fillRoundedRectangle (cell, twoRows ? 5.0f : 7.0f);
            g.setColour (current ? colours::background : colours::text);
            g.setFont (font (twoRows ? 11.5f : 12.5f, true));
            g.drawText (stepNames[i], cell, juce::Justification::centred, false);
        }
    }

    // The chosen rhythm, drawn as its hits across one bar of sixteen steps.
    if (lastWaiting)
    {
        g.setColour (colours::coral);
        g.setFont (font (11.5f));
        g.drawFittedText ("Waiting for your DAW to play", rhythmArea, juce::Justification::centred, 2);
    }
    else
    {
        const auto& allRhythms = posy::rhythms();
        const auto& rhythm = allRhythms[(size_t) juce::jlimit (0, (int) allRhythms.size() - 1, lastRhythm)];
        const auto lane = rhythmArea.toFloat().withSizeKeepingCentre ((float) rhythmArea.getWidth(), 14.0f);

        g.setColour (colours::pad);
        g.fillRoundedRectangle (lane, 4.0f);

        // A tick on each beat.
        g.setColour (colours::muted.withAlpha (0.35f));
        for (int beat = 1; beat < 4; ++beat)
            g.fillRect (lane.getX() + lane.getWidth() * (float) beat / 4.0f - 0.5f, lane.getY() + 3.0f, 1.0f, lane.getHeight() - 6.0f);

        g.setColour (colours::teal);
        for (int h = 0; h < rhythm.numHits; ++h)
        {
            const float start = rhythm.hits[h].start / 16.0f;
            const float end = juce::jmin (1.0f, (rhythm.hits[h].start + rhythm.hits[h].length) / 16.0f);
            g.fillRoundedRectangle (lane.getX() + start * lane.getWidth() + 1.0f, lane.getY() + 2.0f,
                                    juce::jmax (3.0f, (end - start) * lane.getWidth() - 2.0f), lane.getHeight() - 4.0f, 3.0f);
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
    // Everything is laid out at the natural size and scaled to fit the window, in the middle of it.
    const float scale = juce::jmin ((float) getWidth() / (float) editorWidth, (float) getHeight() / (float) editorHeight);
    if (scale <= 0.0f)
        return;

    layout = juce::AffineTransform::scale (scale).translated (((float) getWidth() - (float) editorWidth * scale) * 0.5f,
                                                              ((float) getHeight() - (float) editorHeight * scale) * 0.5f);
    for (auto* child : getChildren())
        if (child != resizableCorner.get() && child != &tooltips)
            child->setTransform (layout);

    processor.setEditorScale (scale);

    auto area = juce::Rectangle<int> (editorWidth, editorHeight);

    auto header = area.removeFromTop (60).reduced (16, 14);
    scaleBox.setBounds (header.removeFromRight (150));
    header.removeFromRight (8);
    keyBox.setBounds (header.removeFromRight (64));
    header.removeFromRight (8);
    keyLockButton.setBounds (header.removeFromRight (92));
    header.removeFromRight (28);
    soundBox.setBounds (header.removeFromRight (170));
    header.removeFromRight (58 + 20);   // the SOUND caption
    mapButton.setBounds (header.removeFromRight (56).withSizeKeepingCentre (56, 26));
    mapOverlay.setBounds (0, 0, editorWidth, editorHeight);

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
        mapOverlay.hintArea = statusArea;
    }

    // The key column down the right-hand side
    {
        auto column = area.removeFromRight (keyColumnWidth);
        area.removeFromRight (12);

        keyPanel = column.removeFromTop (280);
        column.removeFromTop (12);
        progressionPanel = column.removeFromTop (204);

        const int diameter = CircleOfFifths::diameter;
        circle.setBounds (juce::Rectangle<int> (diameter, diameter).withCentre ({ keyPanel.getCentreX(), keyPanel.getY() + 36 + diameter / 2 }));

        auto inner = progressionPanel.reduced (14, 0).withTrimmedTop (34).withTrimmedBottom (12);
        keyChords.setBounds (inner.removeFromTop (42));
        inner.removeFromTop (8);
        auto row = inner.removeFromTop (28);
        playButton.setBounds (row.removeFromRight (32));
        row.removeFromRight (4);
        holdButton.setBounds (row.removeFromRight (32));
        row.removeFromRight (4);
        midiDrag.setBounds (row.removeFromRight (32));
        row.removeFromRight (4);
        progressionBox.setBounds (row);
        inner.removeFromTop (6);
        auto rhythmRow = inner.removeFromTop (28);
        rhythmBox.setBounds (rhythmRow.removeFromLeft (118));
        rhythmRow.removeFromLeft (8);
        rhythmArea = rhythmRow;
        inner.removeFromTop (6);
        stepsArea = inner;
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
