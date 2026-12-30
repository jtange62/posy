// Renders the editor to PNG files without opening a window, to check the layout.
// Usage: PosySnapshot <output folder>

#include "../Source/PluginEditor.h"
#include "../Source/PluginProcessor.h"

namespace
{
void setParam (PosyProcessor& processor, const char* id, float plainValue)
{
    auto* parameter = processor.apvts.getParameter (id);
    parameter->setValueNotifyingHost (parameter->convertTo0to1 (plainValue));
}

void pump (int milliseconds)
{
    juce::MessageManager::getInstance()->runDispatchLoopUntil (milliseconds);
}

int failures = 0;

void check (bool condition, const juce::String& what)
{
    if (! condition)
    {
        ++failures;
        std::cout << "  FAIL: " << what << std::endl;
    }
}

juce::Button& button (juce::Component& editor, const char* id)
{
    return *dynamic_cast<juce::Button*> (editor.findChildWithID (id));
}

juce::AlertWindow* openDialog()
{
    return dynamic_cast<juce::AlertWindow*> (juce::ModalComponentManager::getInstance()->getModalComponent (0));
}

bool save (juce::Component& editor, const juce::File& file)
{
    const auto image = editor.createComponentSnapshot (editor.getLocalBounds(), true, 2.0f);
    file.deleteFile();
    juce::FileOutputStream stream (file);
    return stream.openedOk() && juce::PNGImageFormat().writeImageToStream (image, stream);
}
}

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;
    const juce::File folder (argc > 1 ? juce::String (argv[1]) : juce::File::getCurrentWorkingDirectory().getFullPathName());

    // Mappings are read from and written to a file of the test's own, not yours.
    const auto mapFile = folder.getChildFile ("midi-map-test.json");
    mapFile.deleteFile();
    _putenv_s ("POSY_MIDI_MAP_FILE", mapFile.getFullPathName().toRawUTF8());

    PosyProcessor processor;
    processor.setPlayConfigDetails (0, 2, 48000.0, 512);
    processor.prepareToPlay (48000.0, 512);

    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
    juce::AudioBuffer<float> buffer (2, 512);
    bool ok = true;

    // 1. Idle.
    pump (150);
    ok = save (*editor, folder.getChildFile ("posy-idle.png")) && ok;

    // 2. Holding a chord: Min + m7 + 9 keyswitches and an A.
    juce::MidiBuffer midi;
    for (int note : { 38, 45, 48, 69 })
        midi.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 100), 0);
    processor.processBlock (buffer, midi);
    pump (150);
    ok = save (*editor, folder.getChildFile ("posy-chord.png")) && ok;

    // 3. Arp mode with key lock and pads latched.
    setParam (processor, ids::mode, 2.0f);
    setParam (processor, ids::keyLock, 1.0f);
    setParam (processor, ids::quality, 3.0f);
    setParam (processor, ids::extMaj7, 1.0f);
    setParam (processor, ids::tone, 0.6f);
    setParam (processor, ids::attack, -0.5f);
    setParam (processor, ids::keyswitches, 0.0f);
    midi.clear();
    processor.processBlock (buffer, midi);
    pump (150);
    ok = save (*editor, folder.getChildFile ("posy-arp.png")) && ok;

    // 4. Strum mode.
    setParam (processor, ids::mode, 1.0f);
    midi.clear();
    processor.processBlock (buffer, midi);
    pump (150);
    ok = save (*editor, folder.getChildFile ("posy-strum.png")) && ok;

    // 5. The key section: circle of fifths, the chords of the key, and progressions.
    auto* posyEditor = dynamic_cast<PosyEditor*> (editor.get());
    {
        const auto chordNow = [&]
        {
            const auto bits = processor.performer.displayChord.load();
            return (bits & 0x80000000u) != 0 ? juce::String (posy::chordName ((int) ((bits >> 24) & 0xfu), bits & 0xffffffu)) : juce::String();
        };
        const auto run = [&] (int blocks)
        {
            for (int i = 0; i < blocks; ++i)
            {
                midi.clear();
                processor.processBlock (buffer, midi);
            }
        };
        const auto value = [&] (const char* id) { return processor.apvts.getRawParameterValue (id)->load(); };

        // Start clean: default settings, no keys held.
        processor.applyPreset (posy::factoryPresets().front(), false);
        midi.clear();
        for (int note : { 38, 45, 48, 69 })
            midi.addEvent (juce::MidiMessage::noteOff (1, note), 0);
        processor.processBlock (buffer, midi);
        pump (60);
        check (chordNow().isEmpty(), "Nothing is playing to begin with");

        auto& circle = *dynamic_cast<CircleOfFifths*> (editor->findChildWithID ("circle"));
        auto& keyChords = *dynamic_cast<KeyChordStrip*> (editor->findChildWithID ("keyChords"));
        auto& progressionList = *dynamic_cast<juce::ComboBox*> (editor->findChildWithID ("progressionList"));
        auto& play = button (*editor, "progressionPlay");

        // Where the chords are on the circle (it is 232 across).
        const auto at = [&] (float x, float y) { return circle.placeAt ({ x, y }); };
        check (at (116.0f, 16.0f) == posy::CirclePlace { posy::Ring::Major, 0 }, "The top of the outer ring is C");
        check (at (216.0f, 116.0f) == posy::CirclePlace { posy::Ring::Major, 3 }, "Three o'clock on the outer ring is A");
        check (at (149.0f, 58.8f) == posy::CirclePlace { posy::Ring::Minor, 1 }, "One o'clock on the middle ring is Em");
        check (! at (116.0f, 116.0f).has_value(), "The centre is not a chord");

        // Picking a key on the circle sets the key and turns key lock on.
        check (value (ids::keyLock) < 0.5f, "Key lock starts off");
        circle.onKeyChosen (7, false);
        check (juce::roundToInt (value (ids::keyRoot)) == 7 && juce::roundToInt (value (ids::scale)) == 0 && value (ids::keyLock) > 0.5f,
               "Picking G on the circle sets G major and turns key lock on");
        circle.onKeyChosen (4, true);
        check (juce::roundToInt (value (ids::keyRoot)) == 4 && juce::roundToInt (value (ids::scale)) == 1, "Picking Em sets E minor");
        circle.onKeyChosen (7, false);
        pump (60);

        // Holding one of the key's chord buttons plays that chord.
        const auto inG = posy::chordsInKey (7, posy::Scale::Major);
        keyChords.onKey (inG[5].note, true);
        run (2);
        check (chordNow() == "Em", "The vi button in G plays Em, got " + chordNow());
        keyChords.onKey (inG[5].note, false);
        run (2);
        check (chordNow().isEmpty(), "Letting go of the button stops the chord");

        // A progression plays its chords one bar at a time (a bar is 96000 samples here).
        check (! play.isEnabled(), "Play is off until a progression is chosen");
        const auto listed = [&] (bool enabled)
        {
            // Progressions that can be picked, or the greyed-out notes under a genre that has none for this key.
            int count = 0;
            for (int i = 0; i < progressionList.getNumItems(); ++i)
                if (const int id = progressionList.getItemId (i); id >= 2 && progressionList.isItemEnabled (id) == enabled)
                    ++count;
            return count;
        };
        check (listed (true) == 59 && listed (false) == 2, "Major keys list 59 progressions, and say trap and drill are for minor keys");
        auto& midiDrag = *dynamic_cast<MidiDragHandle*> (editor->findChildWithID ("progressionMidi"));
        check (! midiDrag.isEnabled(), "The MIDI handle is off until a progression is chosen");
        check (! editor->findChildWithID ("progressionHold")->isEnabled(), "and so is the hold button");
        progressionList.setSelectedId (posy::progressionIndex ("pop") + 2, juce::sendNotificationSync);
        pump (60);
        check (processor.progression() == posy::progressionIndex ("pop") && play.isEnabled(), "Choosing a progression enables Play");
        play.onClick();
        check (processor.isProgressionPlaying(), "Play starts the progression");

        juce::StringArray heard;
        juce::Array<int> steps;
        run (47);
        for (int bar = 0; bar < 5; ++bar)
        {
            heard.add (chordNow());
            steps.add (processor.progressionStep());

            if (bar == 2)
            {
                pump (80);
                ok = save (*editor, folder.getChildFile ("posy-key.png")) && ok;
            }

            run (188);
        }
        check (heard.joinIntoString (" ") == "G D Em C G", "Pop in G plays G D Em C and loops, got " + heard.joinIntoString (" "));
        check (steps == juce::Array<int> ({ 0, 1, 2, 3, 0 }), "The bar being played is reported");

        // Changing key while it plays moves the chords with it.
        circle.onKeyChosen (0, false);
        run (2);
        check (juce::StringArray ({ "C", "G", "Am", "F" }).contains (chordNow()), "A key change moves the progression, got " + chordNow());

        play.onClick();
        run (2);
        check (! processor.isProgressionPlaying() && chordNow().isEmpty() && processor.progressionStep() == -1, "Stop stops it");

        // The chosen progression is part of the saved state.
        {
            juce::MemoryBlock state;
            processor.getStateInformation (state);
            processor.setProgression (-1);
            processor.setStateInformation (state.getData(), (int) state.getSize());
            check (processor.progression() == posy::progressionIndex ("pop"), "The chosen progression survives a state save and reload");
        }

        // Genre progressions bring their own sevenths and ninths.
        circle.onKeyChosen (0, false);
        progressionList.setSelectedId (posy::progressionIndex ("rnb-neo") + 2, juce::sendNotificationSync);
        pump (60);
        check (midiDrag.isEnabled(), "The MIDI handle is on once a progression is chosen");
        play.onClick();
        heard.clear();
        run (47);
        for (int bar = 0; bar < 4; ++bar)
        {
            heard.add (chordNow());
            run (188);
        }
        check (heard.joinIntoString (" ") == "Dm9 G7 Cmaj9 Fmaj7", "Neo soul in C plays Dm9 G7 Cmaj9 Fmaj7, got " + heard.joinIntoString (" "));
        play.onClick();
        run (2);
        processor.keyboardState.noteOn (1, 62, 0.8f);
        run (2);
        check (chordNow() == "Dm", "Once it stops, a key played by hand is a plain chord again, got " + chordNow());
        processor.keyboardState.noteOff (1, 62, 0.0f);
        run (2);

        // The progression's chords can be held from the window, each with its seventh or ninth.
        {
            check (posyEditor->numSteps() == 4, "Neo soul shows four chords to press");
            posyEditor->pressStep (2);
            run (3);
            check (chordNow() == "Cmaj9", "Pressing the third chord plays Cmaj9, got " + chordNow());
            ok = save (*editor, folder.getChildFile ("posy-pill-held.png")) && ok;
            posyEditor->releaseStep();
            run (3);
            check (chordNow().isEmpty(), "Letting go stops it");

            // By the mouse, on the second chord's pill.
            const auto source = juce::Desktop::getInstance().getMainMouseSource();
            const auto mouse = [&] (juce::Point<float> p, juce::ModifierKeys mods)
            {
                return juce::MouseEvent (source, p, mods, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, editor.get(), editor.get(),
                                         juce::Time::getCurrentTime(), p, juce::Time::getCurrentTime(), 1, false);
            };
            const juce::Point<float> second (1058.0f, 564.0f);   // inside the second of four pills
            editor->mouseMove (mouse (second, {}));
            editor->mouseDown (mouse (second, juce::ModifierKeys::leftButtonModifier));
            run (3);
            check (chordNow() == "G7", "Clicking the second pill plays G7, got " + chordNow());
            editor->mouseUp (mouse (second, {}));
            run (3);
            check (chordNow().isEmpty(), "and releasing the mouse lets go");
            editor->mouseDown (mouse ({ 1058.0f, 480.0f }, juce::ModifierKeys::leftButtonModifier));
            editor->mouseUp (mouse ({ 1058.0f, 480.0f }, {}));
            run (3);
            check (chordNow().isEmpty(), "A click elsewhere in the panel plays nothing");

            // A key held by hand is not let go by pressing and releasing the pill of the same chord.
            {
                processor.keyboardState.noteOn (1, 62, 0.8f);
                run (3);
                check (chordNow() == "Dm", "A D held by hand in C major is Dm, got " + chordNow());
                posyEditor->pressStep (0);
                run (3);
                check (chordNow() == "Dm9", "Its pill adds the ninth, got " + chordNow());
                posyEditor->releaseStep();
                run (3);
                check (chordNow() == "Dm", "Letting go of the pill leaves the held key sounding, plain again, got " + chordNow());
                processor.keyboardState.noteOff (1, 62, 0.0f);
                run (3);
                check (chordNow().isEmpty(), "and it stops when the key is let go");
                processor.keyboardState.noteOn (1, 62, 0.8f);
                run (3);
                check (chordNow() == "Dm", "Pressed again it is plain, got " + chordNow());
                processor.keyboardState.noteOff (1, 62, 0.0f);
                run (3);
            }

            // The window resizes, and everything in it scales to fit.
            {
                auto& holdButton = *editor->findChildWithID ("progressionHold");
                const auto natural = editor->getLocalArea (&holdButton, holdButton.getLocalBounds());
                check (editor->isResizable() && natural.getWidth() == 32, "The window can be resized");

                editor->setSize (1884, 918);
                pump (20);
                const auto larger = editor->getLocalArea (&holdButton, holdButton.getLocalBounds());
                check (std::abs (larger.getWidth() - 48) <= 1 && std::abs ((float) larger.getX() - (float) natural.getX() * 1.5f) <= 1.0f,
                       "At one and a half times the size the buttons are too, got " + larger.toString());
                check (std::abs (processor.editorScale() - 1.5f) < 0.01f, "and the size is kept for next time");
                editor->mouseDown (mouse (second * 1.5f, juce::ModifierKeys::leftButtonModifier));
                run (3);
                check (chordNow() == "G7", "The pills are pressed where they are drawn at the new size, got " + chordNow());
                ok = save (*editor, folder.getChildFile ("posy-large.png")) && ok;
                editor->mouseUp (mouse (second * 1.5f, {}));
                run (3);

                // A window of another shape keeps the whole layout, in its middle.
                editor->setSize (1000, 612);
                pump (20);
                const auto fitted = editor->getLocalArea (&holdButton, holdButton.getLocalBounds());
                const float fit = 1000.0f / 1256.0f;
                check (editor->getLocalBounds().contains (fitted) && std::abs ((float) fitted.getY() - ((float) natural.getY() * fit + (612.0f - 612.0f * fit) * 0.5f)) <= 1.5f,
                       "A narrower window fits everything in and centres it, got " + fitted.toString());
                ok = save (*editor, folder.getChildFile ("posy-narrow.png")) && ok;

                editor->setSize (754, 367);
                pump (20);
                ok = save (*editor, folder.getChildFile ("posy-small.png")) && ok;

                editor->setSize (1256, 612);
                pump (20);
                check (editor->getLocalArea (&holdButton, holdButton.getLocalBounds()) == natural && std::abs (processor.editorScale() - 1.0f) < 0.001f,
                       "Back at the natural size everything is where it was");
            }

            // Hold to play: the progression runs from its first chord while the button is down.
            {
                auto& hold = *dynamic_cast<juce::Button*> (editor->findChildWithID ("progressionHold"));
                check (hold.isEnabled() && ! processor.isProgressionPlaying(), "The hold button is ready once a progression is chosen");
                hold.setState (juce::Button::buttonDown);
                run (20);
                pump (60);
                check (processor.isProgressionPlaying() && chordNow() == "Dm9" && processor.progressionStep() == 0,
                       "Holding it plays the progression from its first chord, got " + chordNow());
                check (play.getToggleState(), "and the play button shows it is playing");
                ok = save (*editor, folder.getChildFile ("posy-hold.png")) && ok;
                run (188);
                check (chordNow() == "G7" && processor.progressionStep() == 1, "It carries on to the next chord while held, got " + chordNow());
                hold.setState (juce::Button::buttonNormal);
                run (3);
                check (! processor.isProgressionPlaying() && chordNow().isEmpty() && processor.progressionStep() == -1, "Letting go stops it");

                // Held again, it starts over from the first chord.
                hold.setState (juce::Button::buttonDown);
                run (20);
                check (chordNow() == "Dm9", "Held again it starts from the first chord, got " + chordNow());
                hold.setState (juce::Button::buttonNormal);
                run (3);

                // The play button's loop ends too when the hold button is pressed and let go.
                play.onClick();
                run (20);
                hold.setState (juce::Button::buttonDown);
                run (5);
                check (processor.isProgressionPlaying(), "Pressed while it loops, it keeps playing");
                hold.setState (juce::Button::buttonNormal);
                run (3);
                check (! processor.isProgressionPlaying(), "and letting go stops the loop");
                pump (60);
            }

            // Pressed while the progression plays that very chord: it stops, and the chord stays down.
            play.onClick();
            run (20);
            check (chordNow() == "Dm9" && processor.isProgressionPlaying(), "The progression is playing its first chord");
            posyEditor->pressStep (0);
            run (1);
            check (! processor.isProgressionPlaying() && processor.progressionStep() == -1, "Pressing a chord stops the progression");
            run (10);
            check (chordNow() == "Dm9", "and the pressed chord sounds on, got " + chordNow());
            posyEditor->releaseStep();
            run (3);
            check (chordNow().isEmpty(), "until it is let go");

            processor.keyboardState.noteOn (1, 62, 0.8f);
            run (2);
            check (chordNow() == "Dm", "Afterwards a key played by hand is a plain chord, got " + chordNow());
            processor.keyboardState.noteOff (1, 62, 0.0f);
            run (2);
        }

        // The MIDI handle writes the progression as a file to drag into a DAW.
        {
            const auto midiFolder = folder.getChildFile ("midi-test");
            midiFolder.deleteRecursively();
            posyEditor->setMidiFolder (midiFolder);
            const auto file = midiDrag.onFileNeeded();
            check (file.existsAsFile() && file.getFileName() == "Neo soul in C major.mid" && file.getParentDirectory() == midiFolder,
                   "The MIDI handle writes 'Neo soul in C major.mid', got " + file.getFullPathName());

            juce::MidiFile midiFile;
            juce::FileInputStream stream (file);
            const bool readable = stream.openedOk() && midiFile.readFrom (stream) && midiFile.getNumTracks() == 1;
            check (readable, "The file reads back as a MIDI file");

            if (readable)
            {
                // Each bar's notes are the chord the plugin plays for that bar: Dm9, G7, Cmaj9, Fmaj7.
                juce::StringArray bars;
                const auto& track = *midiFile.getTrack (0);
                for (int bar = 0; bar < 4; ++bar)
                {
                    uint32_t mask = 0;
                    const int roots[] = { 2, 7, 0, 5 };
                    for (int i = 0; i < track.getNumEvents(); ++i)
                        if (const auto& m = track.getEventPointer (i)->message; m.isNoteOn() && m.getTimeStamp() == bar * 1920.0)
                            mask |= 1u << ((m.getNoteNumber() - roots[bar] + 120) % 12);
                    // Ninths sit two semitones above the root; the chord namer wants them at fourteen.
                    if ((mask & (1u << 2)) != 0)
                        mask = (mask & ~(1u << 2)) | (1u << 14);
                    bars.add (posy::chordName (roots[bar], mask));
                }
                check (bars.joinIntoString (" ") == "Dm9 G7 Cmaj9 Fmaj7", "The file holds Dm9 G7 Cmaj9 Fmaj7, got " + bars.joinIntoString (" "));
                check (midiFile.getLastTimestamp() == 4 * 1920.0, "and is four bars long");
            }

            // The key it is written in follows the key that is chosen.
            circle.onKeyChosen (7, false);
            pump (60);
            check (midiDrag.onFileNeeded().getFileName() == "Neo soul in G major.mid", "In G it is named for G");
            circle.onKeyChosen (0, false);
            midiFolder.deleteRecursively();
        }

        // In a DAW the progression follows the transport. (A bar is 96000 samples: 187.5 blocks.)
        {
            struct Transport final : juce::AudioPlayHead
            {
                bool playing = false;
                double beats = 0.0;

                juce::Optional<PositionInfo> getPosition() const override
                {
                    PositionInfo info;
                    info.setIsPlaying (playing);
                    info.setBpm (120.0);
                    info.setPpqPosition (beats);
                    info.setPpqPositionOfLastBarStart (std::floor (beats / 4.0) * 4.0);
                    info.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
                    return info;
                }
            };

            Transport transport;
            processor.setPlayHead (&transport);
            const auto runHost = [&] (int blocks)
            {
                for (int i = 0; i < blocks; ++i)
                {
                    midi.clear();
                    processor.processBlock (buffer, midi);
                    if (transport.playing)
                        transport.beats += 512.0 / 24000.0;
                }
            };

            circle.onKeyChosen (0, false);
            progressionList.setSelectedId (posy::progressionIndex ("pop") + 2, juce::sendNotificationSync);
            pump (60);

            // With the DAW stopped, Play previews the progression on its own.
            play.onClick();
            runHost (47);
            check (chordNow() == "C" && ! processor.isWaitingForHost(), "With the DAW stopped, Play previews the progression");

            // The DAW starts in the middle of its third bar: the third chord, then the fourth on the bar line.
            transport.beats = 10.0;
            transport.playing = true;
            runHost (2);
            check (chordNow() == "Am" && processor.progressionStep() == 2, "When the DAW plays, the progression joins at its bar, got " + chordNow());
            runHost (91);
            check (chordNow() == "Am", "It holds the chord to the end of the bar");
            runHost (3);
            check (chordNow() == "F" && processor.progressionStep() == 3, "and changes on the DAW's bar line, got " + chordNow());

            // The DAW loops back to its first bar.
            transport.beats = 0.0;
            runHost (2);
            check (chordNow() == "C" && processor.progressionStep() == 0, "A loop back to bar one plays the first chord, got " + chordNow());

            // The DAW stops: the progression goes quiet but stays switched on, and says it is waiting.
            transport.playing = false;
            runHost (2);
            pump (80);
            check (chordNow().isEmpty() && processor.isProgressionPlaying() && processor.isWaitingForHost() && processor.progressionStep() == -1,
                   "When the DAW stops the progression goes quiet and waits");
            ok = save (*editor, folder.getChildFile ("posy-waiting.png")) && ok;

            // The DAW plays again, from its second bar.
            transport.beats = 4.0;
            transport.playing = true;
            runHost (2);
            check (chordNow() == "G" && ! processor.isWaitingForHost(), "and starts again with the DAW, got " + chordNow());

            // While it waits, one click switches it off; the next previews it.
            transport.playing = false;
            runHost (2);
            play.onClick();
            runHost (2);
            check (! processor.isProgressionPlaying() && ! processor.isWaitingForHost() && chordNow().isEmpty(), "A click while it waits switches it off");
            play.onClick();
            runHost (2);
            check (chordNow() == "C" && ! processor.isWaitingForHost(), "and another previews it again");

            // Switched on while the DAW is already playing, it joins straight away.
            play.onClick();
            runHost (2);
            transport.beats = 13.0;
            transport.playing = true;
            runHost (2);
            check (chordNow().isEmpty(), "A progression that is off stays off when the DAW plays");
            play.onClick();
            runHost (2);
            check (chordNow() == "F", "Switched on while the DAW plays, it joins at the DAW's bar, got " + chordNow());

            // HOLD while the DAW plays starts on the first chord, and moves on at the DAW's bar lines.
            {
                play.onClick();
                runHost (2);
                auto& hold = *dynamic_cast<juce::Button*> (editor->findChildWithID ("progressionHold"));
                transport.beats = 10.0;   // the middle of the DAW's third bar
                hold.setState (juce::Button::buttonDown);
                runHost (2);
                check (chordNow() == "C" && processor.progressionStep() == 0, "HOLD while the DAW plays starts on the first chord, got " + chordNow());
                runHost (91);
                check (chordNow() == "C", "It holds that chord to the DAW's bar line");
                runHost (3);
                check (chordNow() == "G" && processor.progressionStep() == 1, "and goes on to the second chord there, got " + chordNow());
                hold.setState (juce::Button::buttonNormal);
                runHost (2);
                check (chordNow().isEmpty() && ! processor.isProgressionPlaying(), "Letting go of HOLD stops it");

                // Play still joins at the DAW's own bar afterwards (now its fourth).
                play.onClick();
                runHost (2);
                check (chordNow() == "F" && processor.progressionStep() == 3, "Play afterwards joins at the DAW's bar again, got " + chordNow());
            }

            play.onClick();
            transport.playing = false;
            runHost (2);
            processor.setPlayHead (nullptr);
            check (chordNow().isEmpty() && ! processor.isProgressionPlaying(), "Off again");
        }

        // Rhythms: when in the bar the progression strikes its chords. (A sixteenth is 6000 samples.)
        auto& rhythmList = *dynamic_cast<juce::ComboBox*> (editor->findChildWithID ("rhythmList"));
        {
            check (processor.rhythm() == 0 && rhythmList.getText() == "Held", "The rhythm starts as Held");
            rhythmList.setSelectedId (posy::rhythmIndex ("offbeats") + 1, juce::sendNotificationSync);
            pump (60);
            check (processor.rhythm() == posy::rhythmIndex ("offbeats") && rhythmList.getText() == "Offbeats", "Choosing a rhythm sets it");

            play.onClick();
            run (10);
            check (chordNow().isEmpty() && processor.progressionStep() == 0, "Offbeats is silent on the beat, with the bar still lit");
            run (20);
            check (chordNow() == "C", "and strikes on the 'and', got " + chordNow());
            run (15);
            check (chordNow().isEmpty(), "then lets go before the next beat");
            play.onClick();
            run (2);

            // The rhythm is part of the saved state.
            {
                juce::MemoryBlock state;
                processor.getStateInformation (state);
                processor.setRhythm (0);
                processor.setStateInformation (state.getData(), (int) state.getSize());
                pump (60);
                check (processor.rhythm() == posy::rhythmIndex ("offbeats") && rhythmList.getText() == "Offbeats", "The rhythm survives a state save and reload");
            }

            // The MIDI handle writes the clip in the rhythm.
            const auto midiFolder = folder.getChildFile ("midi-test");
            midiFolder.deleteRecursively();
            posyEditor->setMidiFolder (midiFolder);
            const auto file = midiDrag.onFileNeeded();
            check (file.getFileName() == "Pop in C major (Offbeats).mid", "The MIDI file is named for its rhythm, got " + file.getFileName());

            juce::MidiFile midiFile;
            juce::FileInputStream stream (file);
            int ons = 0;
            double firstOn = -1.0;
            if (stream.openedOk() && midiFile.readFrom (stream) && midiFile.getNumTracks() == 1)
                for (int i = 0; i < midiFile.getTrack (0)->getNumEvents(); ++i)
                    if (const auto& m = midiFile.getTrack (0)->getEventPointer (i)->message; m.isNoteOn())
                    {
                        firstOn = firstOn < 0.0 ? m.getTimeStamp() : firstOn;
                        ++ons;
                    }
            check (ons == 64 && firstOn == 240.0, "and holds sixteen offbeat chords, the first half a beat in");
            midiFolder.deleteRecursively();

            rhythmList.setSelectedId (1, juce::sendNotificationSync);
            pump (60);
            check (processor.rhythm() == 0, "Back to Held");
        }

        // Minor keys have their own progressions, so the choice is cleared.
        circle.onKeyChosen (9, true);
        pump (80);
        check (processor.progression() == -1, "Moving to a minor key clears a major-key progression");
        check (listed (true) == 78 && listed (false) == 0, "Minor keys list 78 progressions");
        check (! midiDrag.isEnabled(), "With no progression the MIDI handle is off again");
        ok = save (*editor, folder.getChildFile ("posy-key-minor.png")) && ok;

        // A house progression in A minor in a house rhythm, for the picture, and its list.
        progressionList.setSelectedId (posy::progressionIndex ("house-deep") + 2, juce::sendNotificationSync);
        rhythmList.setSelectedId (posy::rhythmIndex ("piano") + 1, juce::sendNotificationSync);
        pump (60);
        play.onClick();
        run (47 + 188);
        pump (80);
        check (chordNow() == "Dm9", "Deep in A minor reaches Dm9 in bar two, got " + chordNow());
        ok = save (*editor, folder.getChildFile ("posy-genre.png")) && ok;

        save (*editor, folder.getChildFile ("posy-12-bar.png"));

        // The busiest rhythm still draws as separate hits.
        rhythmList.setSelectedId (posy::rhythmIndex ("sixteenths") + 1, juce::sendNotificationSync);
        pump (60);
        check (rhythmList.getText() == "Sixteenths" && rhythmList.getNumItems() == (int) posy::rhythms().size(), "Every rhythm is in the list");
        ok = save (*editor, folder.getChildFile ("posy-rhythm-sixteenths.png")) && ok;
        rhythmList.setSelectedId (posy::rhythmIndex ("piano") + 1, juce::sendNotificationSync);
        pump (60);

        rhythmList.showPopup();
        pump (200);
        for (int i = 0; i < juce::Desktop::getInstance().getNumComponents(); ++i)
            if (auto* popup = juce::Desktop::getInstance().getComponent (i); popup != nullptr && popup != editor.get())
                ok = save (*popup, folder.getChildFile ("posy-rhythm-list-" + juce::String (i) + ".png")) && ok;
        juce::PopupMenu::dismissAllActiveMenus();
        pump (60);

        progressionList.showPopup();
        pump (200);
        for (int i = 0; i < juce::Desktop::getInstance().getNumComponents(); ++i)
            if (auto* popup = juce::Desktop::getInstance().getComponent (i); popup != nullptr && popup != editor.get())
                ok = save (*popup, folder.getChildFile ("posy-progression-list-" + juce::String (i) + ".png")) && ok;
        juce::PopupMenu::dismissAllActiveMenus();
        pump (60);

        play.onClick();
        run (2);

        // A long progression, to see its two rows of chords.
        progressionList.setSelectedId (posy::progressionIndex ("minor-blues") + 2, juce::sendNotificationSync);
        pump (80);
        ok = save (*editor, folder.getChildFile ("posy-12-bar.png")) && ok;

        progressionList.setSelectedId (1, juce::sendNotificationSync);
        rhythmList.setSelectedId (1, juce::sendNotificationSync);
        pump (60);
    }

    // 6. Presets, using a scratch folder in place of Documents / Posy / Presets.
    auto& presetList = *dynamic_cast<juce::ComboBox*> (editor->findChildWithID ("presetList"));
    const auto scratch = folder.getChildFile ("preset-test");
    scratch.deleteRecursively();
    posyEditor->setPresetFolder (scratch);
    const auto& factory = posy::factoryPresets();

    check (presetList.getText() == "Init *", "Changed settings show a star after the preset name, got: " + presetList.getText());
    check (! button (*editor, "presetDelete").isEnabled(), "Delete is off for a built-in preset");

    // Every built-in preset loads and is recognised as unchanged.
    for (const auto& preset : factory)
    {
        processor.applyPreset (preset, false);
        pump (40);
        check (processor.matches (preset.values) && presetList.getText() == preset.name, "Loads cleanly: " + preset.name);
    }

    // Next and previous step through the list and wrap round.
    processor.applyPreset (factory.front(), false);
    button (*editor, "presetNext").onClick();
    check (processor.loadedPresetName() == factory[1].name, "Next goes to the second preset");
    button (*editor, "presetPrevious").onClick();
    button (*editor, "presetPrevious").onClick();
    check (processor.loadedPresetName() == factory.back().name, "Previous wraps to the last preset");

    // Picking from the list loads the preset.
    presetList.setSelectedId (5, juce::sendNotificationSync);
    check (processor.loadedPresetName() == factory[4].name && processor.matches (factory[4].values), "Picking from the list loads it");
    pump (60);
    ok = save (*editor, folder.getChildFile ("posy-preset.png")) && ok;

    // Save on a built-in preset asks for a name; saving writes a file and selects the new preset.
    setParam (processor, ids::reverb, 0.9f);
    button (*editor, "presetSave").onClick();
    pump (150);
    check (openDialog() != nullptr, "Save on a built-in preset asks for a name");

    if (auto* window = openDialog())
    {
        check (window->getTextEditorContents ("name") == factory[4].name, "The name starts as the loaded preset");
        ok = save (*window, folder.getChildFile ("posy-save-dialog.png")) && ok;
        window->getTextEditor ("name")->setText ("My: Test/Preset");
        window->exitModalState (1);
    }

    pump (150);
    const auto file = scratch.getChildFile ("My_ Test_Preset.json");
    check (file.existsAsFile(), "Saving writes a file with a safe name");
    check (processor.loadedPresetName() == "My: Test/Preset" && processor.loadedPresetIsUser(), "The saved preset becomes the loaded one");
    check (presetList.getText() == "My: Test/Preset", "The list shows the saved preset, got: " + presetList.getText());
    check (button (*editor, "presetDelete").isEnabled(), "Delete is on for your own preset");
    ok = save (*editor, folder.getChildFile ("posy-preset-saved.png")) && ok;

    // The preset list as it looks when open.
    presetList.showPopup();
    pump (250);
    for (int i = 0; i < juce::Desktop::getInstance().getNumComponents(); ++i)
        if (auto* popup = juce::Desktop::getInstance().getComponent (i); popup != nullptr && popup != openDialog())
            ok = save (*popup, folder.getChildFile ("posy-preset-list-" + juce::String (i) + ".png")) && ok;
    juce::PopupMenu::dismissAllActiveMenus();
    pump (100);

    // Save on your own preset writes straight over it.
    setParam (processor, ids::delay, 0.5f);
    pump (60);
    check (presetList.getText() == "My: Test/Preset *", "A changed preset of yours shows the star");
    button (*editor, "presetSave").onClick();
    pump (60);
    check (openDialog() == nullptr && presetList.getText() == "My: Test/Preset", "Save on your own preset saves straight over it");
    const auto reread = posy::loadPresetFolder (scratch);
    check (reread.size() == 1 && processor.matches (reread.front().values), "The file holds the current settings");

    // The loaded preset is part of the saved state.
    {
        juce::MemoryBlock state;
        processor.getStateInformation (state);
        processor.applyPreset (factory.front(), false);
        processor.setStateInformation (state.getData(), (int) state.getSize());
        pump (60);
        check (processor.loadedPresetName() == "My: Test/Preset" && processor.loadedPresetIsUser(), "The loaded preset survives a state save and reload");
        check (presetList.getText() == "My: Test/Preset", "And is shown again after the reload");
    }

    // Delete asks first, then removes the file.
    button (*editor, "presetDelete").onClick();
    pump (150);
    check (openDialog() != nullptr, "Delete asks first");
    if (auto* window = openDialog())
    {
        ok = save (*window, folder.getChildFile ("posy-delete-dialog.png")) && ok;
        window->exitModalState (0);
    }
    pump (100);
    check (file.existsAsFile(), "Cancel keeps the preset");

    button (*editor, "presetDelete").onClick();
    pump (150);
    if (auto* window = openDialog())
        window->exitModalState (1);
    pump (100);
    check (! file.existsAsFile(), "Delete removes the file");
    check (processor.loadedPresetName().isEmpty() && presetList.getText().isEmpty(), "Nothing is loaded after a delete");
    check (! button (*editor, "presetDelete").isEnabled(), "Delete is off again");

    // 7. MAP mode: click MAP, click a control, press a pad; from then on the pad works that control.
    {
        namespace target = posy::maptarget;
        using Source = posy::MapSource;

        const auto send = [&] (std::initializer_list<juce::MidiMessage> messages)
        {
            midi.clear();
            for (const auto& message : messages)
                midi.addEvent (message, 0);
            processor.processBlock (buffer, midi);   // midi now holds what the plugin sent out
        };
        const auto chordNow = [&]
        {
            const auto bits = processor.performer.displayChord.load();
            return (bits & 0x80000000u) != 0 ? juce::String (posy::chordName ((int) ((bits >> 24) & 0xfu), bits & 0xffffffu)) : juce::String();
        };
        const auto value = [&] (const char* id) { return processor.apvts.getRawParameterValue (id)->load(); };
        const auto noteOn = [] (int note, int velocity = 100) { return juce::MidiMessage::noteOn (1, note, (juce::uint8) velocity); };
        const auto noteOff = [] (int note) { return juce::MidiMessage::noteOff (1, note); };
        const auto controller = [] (int number, int amount) { return juce::MidiMessage::controllerEvent (1, number, amount); };

        processor.applyPreset (factory.front(), false);
        setParam (processor, ids::keyRoot, 0.0f);
        setParam (processor, ids::scale, 0.0f);
        processor.setProgression (posy::progressionIndex ("pop"));   // C  G  Am  F
        processor.setProgressionPlaying (false);
        send ({});
        pump (80);

        auto& mapButton = button (*editor, "mapMode");
        auto* overlay = editor->findChildWithID ("mapOverlay");
        check (overlay != nullptr && ! overlay->isVisible() && ! posyEditor->isMapMode(), "MAP mode is off to begin with");
        check (! processor.mappings().hasMidi(), "Nothing is mapped to begin with");

        mapButton.setToggleState (true, juce::sendNotificationSync);
        pump (60);
        check (posyEditor->isMapMode() && overlay != nullptr && overlay->isVisible(), "MAP shows the controls that can be mapped");
        check (! posyEditor->mapTargetBounds (target::hold).isEmpty() && ! posyEditor->mapTargetBounds (target::firstKnob + 6).isEmpty()
                   && ! posyEditor->mapTargetBounds (target::firstStep + 3).isEmpty() && posyEditor->mapTargetBounds (target::firstStep + 4).isEmpty(),
               "It marks HOLD, the knobs and the four chords of the progression, and no fifth chord");
        check (overlay != nullptr && overlay->hitTest (posyEditor->mapTargetBounds (target::hold).getCentreX(), posyEditor->mapTargetBounds (target::hold).getCentreY())
                   && ! overlay->hitTest (mapButton.getBounds().getCentreX(), mapButton.getBounds().getCentreY()),
               "Clicks on a marked control are taken; the MAP button itself still works");

        // A pad: note 40, which would otherwise be the Sus keyswitch.
        posyEditor->chooseMapTarget (target::hold);
        send ({ noteOn (40) });
        pump (80);
        check (processor.mappings().midi (target::hold) == Source { Source::note, 40 }, "The next pad pressed is mapped to the chosen control");
        check (processor.performer.heldKeyswitches.load() == 0 && chordNow().isEmpty(), "A pad pressed to map it plays nothing");
        check (posyEditor->mapTargetText (target::hold) == "E2", "The control shows what it is mapped to, got: " + posyEditor->mapTargetText (target::hold));
        check (mapFile.loadFileAsString().contains ("hold"), "The mapping is saved");
        send ({ noteOff (40) });
        check (! processor.isProgressionPlaying(), "Letting that pad go does nothing yet");

        // A knob.
        posyEditor->chooseMapTarget (target::firstKnob + 6);   // Reverb
        send ({ noteOn (41) });
        pump (80);
        check (processor.mappings().midi (target::firstKnob + 6).kind == Source::none, "A knob cannot be mapped to a pad");
        send ({ controller (21, 90) });
        pump (80);
        check (processor.mappings().midi (target::firstKnob + 6) == Source { Source::cc, 21 }, "Turning a knob maps it");
        check (posyEditor->mapTargetText (target::firstKnob + 6) == "CC 21", "A mapped knob shows its controller number");

        // A typing key, on the third chord of the progression; and a pad on the same control.
        posyEditor->chooseMapTarget (target::firstStep + 2);
        check (! posyEditor->keyPressed (juce::KeyPress (juce::KeyPress::spaceKey)), "Space is never taken: it belongs to the host");
        check (posyEditor->keyPressed (juce::KeyPress ('q')), "A typing key is taken while a control is chosen");
        send ({ noteOn (37) });
        pump (80);
        check (processor.mappings().key (target::firstStep + 2) == Source { Source::key, 'Q' }
                   && processor.mappings().midi (target::firstStep + 2) == Source { Source::note, 37 },
               "A control can have a pad and a typing key");
        check (posyEditor->mapTargetText (target::firstStep + 2) == "C#2 / Q", "Both are shown, got: " + posyEditor->mapTargetText (target::firstStep + 2));

        posyEditor->chooseMapTarget (target::firstChord + 3);   // IV
        send ({ noteOn (39) });
        pump (80);
        ok = save (*editor, folder.getChildFile ("posy-map.png")) && ok;

        // Esc leaves MAP mode.
        check (posyEditor->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)), "Esc is taken in MAP mode");
        pump (60);
        check (! posyEditor->isMapMode() && ! mapButton.getToggleState() && overlay != nullptr && ! overlay->isVisible(), "Esc leaves MAP mode");
        send ({ noteOff (37), noteOff (39), noteOff (41) });

        // The HOLD pad plays the progression while it is down.
        setParam (processor, ids::keyLock, 0.0f);
        send ({ noteOn (40) });
        check (processor.isProgressionPlaying() && processor.progressionStep() == 0 && chordNow() == "C", "The mapped pad works HOLD, got: " + chordNow());
        check (processor.performer.heldKeyswitches.load() == 0, "And is no longer a keyswitch");
        pump (80);
        check (value (ids::keyLock) > 0.5f, "Playing the progression from a pad turns key lock on");
        send ({ noteOff (40) });
        send ({});
        check (! processor.isProgressionPlaying() && chordNow().isEmpty(), "Letting the pad go stops it");

        // The pad on a chord of the key holds that chord.
        send ({ noteOn (39, 90) });
        check (chordNow() == "F", "The mapped pad plays the IV chord, got: " + chordNow());
        send ({ noteOff (39) });
        check (chordNow().isEmpty(), "And lets it go");

        // The pad and the key on the progression's third chord.
        send ({ noteOn (37) });
        check (chordNow() == "Am" && processor.mappedStep() == 2, "The mapped pad holds the progression's third chord, got: " + chordNow());
        pump (80);
        ok = save (*editor, folder.getChildFile ("posy-map-step.png")) && ok;
        send ({ noteOff (37) });
        check (chordNow().isEmpty() && processor.mappedStep() < 0, "And lets it go");

        check (posyEditor->keyPressed (juce::KeyPress ('q')), "The mapped typing key is taken");
        send ({});
        check (chordNow() == "Am", "The mapped typing key holds the chord too, got: " + chordNow());
        pump (80);   // the key is not really down, so the window lets it go
        send ({});
        check (chordNow().isEmpty(), "A typing key that is no longer down is let go");
        check (! posyEditor->keyPressed (juce::KeyPress ('z')), "A key that is not mapped is left for the host");

        // The knob.
        send ({ controller (21, 127) });
        pump (80);
        check (value (ids::reverb) > 0.99f, "The mapped knob turns Reverb up, got: " + juce::String (value (ids::reverb)));
        send ({ controller (21, 0) });
        pump (80);
        check (value (ids::reverb) < 0.01f, "And down");

        // A controller on a button: down in its top half; and pads that change a setting.
        processor.setMapping (target::firstPad + 1, { Source::cc, 30 });          // Min
        processor.setMapping (target::firstMode + 2, { Source::note, 50 });       // Arp
        processor.setMapping (target::presetNext, { Source::note, 51 });
        send ({ controller (30, 127) });
        pump (80);
        check (juce::roundToInt (value (ids::quality)) == 2, "A controller pressed works the Min pad");
        send ({ controller (30, 0) });
        send ({ controller (30, 127) });
        pump (80);
        check (juce::roundToInt (value (ids::quality)) == 0, "Pressed again, it goes back to Auto");
        send ({ noteOn (50), noteOn (51) });
        pump (80);
        check (processor.loadedPresetName() == factory[1].name, "A mapped pad steps to the next preset, got: " + processor.loadedPresetName());
        send ({ noteOff (50), noteOff (51), noteOn (50) });
        pump (80);
        check (juce::roundToInt (value (ids::mode)) == 2, "A mapped pad chooses Arp");
        send ({ noteOff (50) });
        processor.applyPreset (factory.front(), false);

        // No pad works two controls; Play is a toggle.
        processor.setMapping (target::play, { Source::note, 40 });
        check (processor.mappings().midi (target::hold).kind == Source::none && processor.mappings().targetForNote (40) == target::play,
               "A pad mapped to another control leaves the first");
        send ({ noteOn (40) });
        send ({ noteOff (40) });
        check (processor.isProgressionPlaying(), "A pad on Play starts the progression, and it carries on when the pad is let go");
        send ({ noteOn (40) });
        send ({ noteOff (40) });
        send ({});
        check (! processor.isProgressionPlaying(), "Pressed again, it stops");

        // Another Posy, or this one opened again, reads the same mappings.
        {
            PosyProcessor another;
            check (another.mappings().targetForNote (40) == target::play && another.mappings().targetForController (21) == target::firstKnob + 6
                       && another.mappings().targetForKey ('Q') == target::firstStep + 2,
                   "The mappings are there for the next Posy that opens");
        }

        // Delete clears the chosen control.
        mapButton.setToggleState (true, juce::sendNotificationSync);
        posyEditor->chooseMapTarget (target::firstStep + 2);
        check (posyEditor->keyPressed (juce::KeyPress (juce::KeyPress::deleteKey)), "Delete is taken while a control is chosen");
        check (processor.mappings().key (target::firstStep + 2).kind == Source::none && processor.mappings().midi (target::firstStep + 2).kind == Source::none,
               "Delete clears what the chosen control was mapped to");
        mapButton.setToggleState (false, juce::sendNotificationSync);
        check (! posyEditor->isMapMode(), "MAP again leaves MAP mode");
        send ({ noteOn (37) });
        check (processor.performer.heldKeyswitches.load() == 0 && processor.mappings().targetForNote (37) < 0, "A cleared pad plays as it did before");
        send ({ noteOff (37) });

        for (int i = 0; i < target::count; ++i)
            processor.clearMapping (i);
        pump (60);
        mapFile.deleteFile();
    }

    // Closing the plugin window with a dialog open must not crash.
    button (*editor, "presetSaveAs").onClick();
    pump (100);
    check (openDialog() != nullptr, "Save as opens the dialog");
    editor.reset();
    pump (100);
    check (openDialog() == nullptr, "The dialog closes with the plugin window");

    scratch.deleteRecursively();
    std::cout << (failures == 0 ? "Preset checks passed" : "Preset checks FAILED") << std::endl;
    return ok && failures == 0 ? 0 : 1;
}
