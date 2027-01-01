// GrainBox — plugin integration tests (processor + model + editor) without an audio device.
// A JUCE app with a real message loop: the steps advance on a Timer (as SpinDrum's / StockSynth's).
// Usage: grainbox_plugin_tests [screenshot_folder]
// SPDX-License-Identifier: GPL-3.0-or-later
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <BinaryData.h>
#include <thread>

using namespace juce;
using namespace grainbox;

static int failures = 0;
static void check (bool ok, const String& what)
{
    std::cout << (ok ? "  [ok]   " : "  [FAIL] ") << what.toStdString() << std::endl;
    if (! ok) ++failures;
}

static File writeStereoSine (const File& dir, const String& name, double sr, double secs)
{
    auto f = dir.getChildFile (name);
    f.deleteFile();
    std::unique_ptr<OutputStream> os = std::make_unique<FileOutputStream> (f);
    WavAudioFormat wav;
    auto w = wav.createWriterFor (os, AudioFormatWriterOptions {}.withSampleRate (sr).withNumChannels (2).withBitsPerSample (16));
    const int n = (int) (sr * secs);
    AudioBuffer<float> b (2, n);
    for (int i = 0; i < n; ++i)
    {
        // left = a sine, right = its opposite: mixed to mono it cancels out
        const float v = 0.5f * std::sin (2.0f * MathConstants<float>::pi * 440.0f * (float) i / (float) sr);
        b.setSample (0, i, v);
        b.setSample (1, i, -v);
    }
    w->writeFromAudioSampleBuffer (b, 0, n);
    return f;
}

static MouseEvent mouseAt (Component& c, Point<float> p, ModifierKeys mods = {})
{
    auto src = Desktop::getInstance().getMainMouseSource();
    return MouseEvent (src, p, mods, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, Time::getCurrentTime(), p, Time::getCurrentTime(), 1, false);
}

struct Runner : private Timer
{
    File dir, shots, amiu, hole, stereo, sessFile;
    std::unique_ptr<GrainBoxProcessor> proc, proc2;
    std::unique_ptr<GrainBoxEditor> editor;
    AudioBuffer<float> buf { 2, 512 };
    MidiBuffer midi;
    int step = 0, waited = 0;
    MemoryBlock state;
    var savedSession;
    std::function<void()> onDone;
    File broken;
    bool brokenIsFlac = false;
    struct ToastCatcher : Model::Listener
    {
        String last; bool lastIsError = false;
        void toast (const String& t, bool isError) override { last = t; lastIsError = isError; }
    } toasts;
    std::unique_ptr<GrainBoxProcessor> imgProc, imgProc2;
    File png, bad, rateFile;
    int libraryBefore = 0;
    StringArray told;      // by save with sounds
    bool toldBad = false;
    var imageJson;

    float render (int blocks, GrainBoxProcessor& p)
    {
        double sum = 0; int n = 0;
        for (int b = 0; b < blocks; ++b)
        {
            buf.clear();
            p.processBlock (buf, midi);
            for (int i = 0; i < buf.getNumSamples(); ++i)
            {
                sum += buf.getSample (0, i) * buf.getSample (0, i) + buf.getSample (1, i) * buf.getSample (1, i);
                ++n;
            }
        }
        return (float) std::sqrt (sum / std::max (1, n));
    }

    void start()
    {
        dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("grainbox_plugin_tests");
        dir.deleteRecursively();
        dir.createDirectory();
        amiu = File (GRAINBOX_TEST_DATA).getChildFile ("amiu.aif");
        hole = File (GRAINBOX_TEST_DATA).getChildFile ("hole.aif");
        check (amiu.existsAsFile() && hole.existsAsFile(), "test sounds amiu.aif and hole.aif are there");
        stereo = writeStereoSine (dir, "stereo.wav", 48000, 0.5);
        proc = std::make_unique<GrainBoxProcessor>();
        proc->prepareToPlay (48000, 512);
        proc->model.recordingsDir = dir.getChildFile ("recordings");
        proc->recordDir = dir.getChildFile ("rec");
        builtInSound();
        proc->model.deleteAllSamples();   // the tests bring their own
        proc->model.addListener (&toasts);
        editor.reset (static_cast<GrainBoxEditor*> (proc->createEditor()));
        editor->setSize (1280, 820);
        proc->model.importAudioFiles ({ hole, amiu });
        startTimer (20);
    }

    static int packageIndex (Model& mm)
    {
        const auto names = mm.store.displayNames();
        for (int i = 0; i < names.size(); ++i) if (names[i].startsWith ("live 1.2")) return i;
        return -1;
    }

    /** The cards of the panel move, and all of them fold (guide §3). */
    void cardsThatMove (InspectorContent& ic)
    {
        auto& m = proc->model;
        auto& cards = ic.getCards();
        auto shown = [&cards] { return cards.getShown().joinIntoString (" "); };
        auto event = [] (Component& g, float y, int clicks)
        {
            const auto now = Time::getCurrentTime();
            return MouseEvent (Desktop::getInstance().getMainMouseSource(), { 36.0f, y }, ModifierKeys::leftButtonModifier, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &g, &g, now, { 36.0f, 9.0f }, now, clicks, clicks == 1);
        };
        int pointer = 0;
        cards.pointerY = [&pointer] { return pointer; };
        auto take = [&] (const char* name, int y) { auto& g = *cards.getGrip (name); pointer = y; g.mouseDown (event (g, 9.0f, 1)); g.mouseDrag (event (g, 40.0f, 1)); };
        auto drop = [&] (const char* name) { auto& g = *cards.getGrip (name); g.mouseUp (event (g, 40.0f, 1)); };
        m.resetToDefault();
        check (shown() == "space sampling sessions settings" && m.cardOrder.isEmpty(), "cards: the order of the app");
        take ("settings", 2);
        snapshot ("panel_drag@2x.png", 2.0f);
        editor->keyPressed (KeyPress (KeyPress::escapeKey));
        editor->keyStateChanged (false);
        drop ("settings");
        check (shown() == "space sampling sessions settings", "cards: Esc lets it go");
        take ("settings", 2);
        drop ("settings");
        check (shown() == "settings space sampling sessions" && m.cardOrder.joinIntoString (" ") == shown() && ic.foldLine (Model::FoldSettings).getY() == 6, "cards: SETTINGS dragged to the top");
        ic.syncFromModel();
        check (shown() == "settings space sampling sessions", "cards: and it stays there");
        auto& grip = *cards.getGrip ("space");
        m.setActiveSpace (1);
        const int tall = ic.idealHeight();
        grip.mouseDoubleClick (event (grip, 9.0f, 2));
        check (! ic.isCardOpen (Model::FoldSpace) && ic.idealHeight() < tall && ! ic.sampleBox.isVisible() && ic.spaceBadgeText().startsWith ("B") && ic.spaceBadgeText().contains (m.spaceSampleName (1)),
               "cards: a double-click on SPACE's bar closes it, and its title says the space and its sound (" + ic.spaceBadgeText() + ")");
        snapshot ("panel_moved@2x.png", 2.0f);
        // kept with the app's state, not with the sessions
        check (! JSON::toString (m.toSessionJson()).contains ("sampling"), "cards: nothing of them in a session");
        proc->getStateInformation (state);
        proc2 = std::make_unique<GrainBoxProcessor>();
        proc2->prepareToPlay (48000, 512);
        proc2->setStateInformation (state.getData(), (int) state.getSize());
        check (proc2->model.cardOrder == m.cardOrder && ! proc2->model.cardOpen[Model::FoldSpace], "cards: the order and what is open come back with the state");
        {
            std::unique_ptr<GrainBoxEditor> other (static_cast<GrainBoxEditor*> (proc2->createEditor()));
            auto& oc = other->getInspector().content;
            check (oc.getCards().getShown() == cards.getShown() && ! oc.sampleBox.isVisible(), "cards: and a window opened then shows them so");
        }
        proc2.reset();
        m.newSession();
        check (shown() == "settings space sampling sessions" && ! ic.isCardOpen (Model::FoldSpace), "cards: new session leaves the panel as it is");
        m.resetToDefault();
        check (shown() == "space sampling sessions settings" && ic.isCardOpen (Model::FoldSpace) && ic.sampleBox.isVisible() && ! ic.isCardOpen (Model::FoldSampling) && ic.idealHeight() == tall,
               "cards: reset to default brings back the order and what is open");
        cards.pointerY = nullptr;
        m.setActiveSpace (0);
    }

    /** The sound inside the app (guide §4, SYNC row 26). */
    void builtInSound()
    {
        auto has = [] (Model& mm) { return std::any_of (mm.library.begin(), mm.library.end(), [] (auto& s) { return Model::isBuiltIn (s->path); }); };
        auto peakOf = [this] (GrainBoxProcessor& p) { float pk = 0; for (int k = 0; k < 940; ++k) { render (1, p); pk = std::max (pk, buf.getMagnitude (0, 512)); } return pk; };
        {
            // the presets with it, at the first start and with the limiter off
            auto other = std::make_unique<GrainBoxProcessor>();
            other->prepareToPlay (48000, 512);
            auto& mm = other->model;
            mm.setPlaying (true);
            String levels;
            bool sounds = true, clean = true;
            for (int i = 0; i < 4; ++i)
            {
                mm.selectSession (mm.store.displayNames().indexOf (presetNames()[i]));
                mm.setParam ("limiter", 0.0f);
                const float peak = peakOf (*other);
                levels << " " << String (Decibels::gainToDecibels (peak), 1);
                sounds = sounds && peak > 0.03f && has (mm);
                clean = clean && peak < 1.0f;
            }
            check (sounds && clean, "first start: the four presets play with the sound inside the app, under 0 dB (" + levels.trim() + " dB)");
        }
        auto& m = proc->model;
        check (m.library.size() == 1 && m.library[0]->name == "amiu" && Model::isBuiltIn (m.library[0]->path) && near ((float) m.library[0]->duration, 1.19f, 0.01f)
               && m.spaceSample (0) == m.library[0].get() && m.spaceSample (1) == m.library[0].get(), "first start: amiu, inside the app, in both spaces");
        check (! m.isPlaying() && render (20, *proc) < 1.0e-9f, "and it opens stopped, in silence");
        m.setPlaying (true);
        m.setParam ("limiter", 0.0f);
        const float peak = peakOf (*proc);
        check (peak > 0.05f && peak < 0.7f, "Play sounds, at a moderate level (" + String (Decibels::gainToDecibels (peak), 1) + " dB)");
        m.setParam ("limiter", 1.0f);
        m.setPlaying (false);
        const var session = JSON::parse (JSON::toString (m.toSessionJson()));
        check (session["samples"][0]["path"].toString() == "builtin:amiu" && session["samples"][0]["name"].toString() == "amiu", "a session writes it as built in");
        MemoryBlock with, without;
        proc->getStateInformation (with);
        m.deleteSample (m.library[0]->id);
        check (! has (m) && m.spaceSample (0) == nullptr && m.spaceSample (1) == nullptr, "it can be deleted");
        m.newSession();
        check (! has (m), "and new session does not bring it back");
        proc->getStateInformation (without);
        {
            auto other = std::make_unique<GrainBoxProcessor>();
            other->setStateInformation (without.getData(), (int) without.getSize());
            check (other->model.library.empty() && other->model.spaceSample (0) == nullptr, "opened again after deleting it: not there");
            other->setStateInformation (with.getData(), (int) with.getSize());
            check (other->model.library.size() == 1 && has (other->model) && other->model.spaceSample (0) != nullptr && other->model.spaceSample (1) != nullptr,
                   "a state with it: found in the app, with no file");
            restoreOldState (*other, "state_v010.xml");
            check (! has (other->model), "a state from before it does not get it");
        }
        check (m.applySessionJson (session, {}) && has (m) && m.spaceSample (0) != nullptr && m.spaceSample (1) != nullptr && ! m.isLoading(), "a session with it: found in the app");
        {
            // an older version sees a path that is no file: like this one, that is not known here either
            auto other = std::make_unique<GrainBoxProcessor>();
            const var odd = JSON::parse (JSON::toString (session).replace ("builtin:amiu", "builtin:another").replace ("\"amiu\"", "\"another\""));
            other->model.applySessionJson (odd, {});
            check (other->model.spaceSample (0) == nullptr && other->model.lastSessionNote.contains ("missing: another"), "one that it does not know: missing, and it does not fail");
        }
        if (shots != File())
        {
            std::unique_ptr<GrainBoxEditor> ed (static_cast<GrainBoxEditor*> (proc->createEditor()));
            ed->setSize (1280, 820);
            const File f = shots.getChildFile ("first_start.png");
            f.deleteFile();
            FileOutputStream os (f);
            PNGImageFormat().writeImageToStream (ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f), os);
        }
        m.newSession();
        render (40, *proc);   // the fade of its Stop
    }

    bool waitFor (bool cond, const String& what)
    {
        if (cond) { waited = 0; return true; }
        if (++waited > 300) { check (false, "timeout: " + what); waited = 0; return true; }
        return false;
    }

    void snapshot (const String& name, float scale = 1.0f)
    {
        if (shots == File()) return;
        auto img = editor->createComponentSnapshot (editor->getLocalBounds(), true, scale);
        auto f = shots.getChildFile (name);
        f.deleteFile();
        FileOutputStream os (f);
        PNGImageFormat().writeImageToStream (img, os);
    }

    void finish()
    {
        if (proc != nullptr) proc->model.removeListener (&toasts);
        editor.reset();
        imgProc.reset();
        imgProc2.reset();
        proc2.reset();
        proc.reset();
        dir.deleteRecursively();
        stopTimer();
        if (onDone) onDone();
    }

    static bool near (float a, float b, float tol = 1e-4f) { return std::abs (a - b) <= tol; }

    File picture (const String& name, int w, int h, Colour left, Colour right)
    {
        Image img (Image::RGB, w, h, true);
        {
            Graphics g (img);
            g.fillAll (left);
            g.setColour (right);
            g.fillRect (w / 2, 0, w - w / 2, h);
        }
        auto f = dir.getChildFile (name);
        f.deleteFile();
        FileOutputStream os (f);
        PNGImageFormat().writeImageToStream (img, os);
        return f;
    }

    /** A plugin state saved by an earlier version (plugin/tests/data), with its samples in the test data folder. */
    static void restoreOldState (GrainBoxProcessor& p, const String& name)
    {
        const File data (GRAINBOX_TEST_DATA);
        const auto text = data.getChildFile (name).loadFileAsString().replace ("@DATA@", data.getFullPathName().replaceCharacter ('\\', '/'));
        const auto xml = parseXML (text);
        check (xml != nullptr, name + " is there");
        MemoryBlock mb;
        if (xml != nullptr) AudioProcessor::copyXmlToBinary (*xml, mb);
        p.setStateInformation (mb.getData(), (int) mb.getSize());
    }

    static StringArray presetNames() { return { "1 Calm", "2 Rhythm", "3 Melody", "4 Extreme" }; }

    /** Full scale and rich in harmonics: the loudest thing to give the presets. */
    File loudSaw()
    {
        auto f = dir.getChildFile ("saw.wav");
        f.deleteFile();
        std::unique_ptr<OutputStream> os = std::make_unique<FileOutputStream> (f);
        auto w = WavAudioFormat().createWriterFor (os, AudioFormatWriterOptions {}.withSampleRate (48000).withNumChannels (1).withBitsPerSample (24));
        AudioBuffer<float> b (1, 96000);
        for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, 0.999f * (2.0f * (float) std::fmod (i * 110.0 / 48000.0, 1.0) - 1.0f));
        w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        return f;
    }

    // a point of the field with no box, near the top left corner of a half
    Point<float> emptyPoint (FieldComponent& field, int space) const
    {
        const auto h = field.halfBounds (space);
        return { h.getX() + 3.0f, h.getY() + 2.0f };
    }

    void timerCallback() override
    {
        auto& m = proc->model;
        auto& field = editor->getField();
        auto& insp = editor->getInspector().content;
        switch (step)
        {
            case 0:
            {
                if (! waitFor (m.library.size() == 2 && ! m.isLoading(), "sample load")) return;
                check (m.library[0]->name == "amiu" && m.library[1]->name == "hole", "two sounds loaded, natural order");
                check (near ((float) m.library[0]->duration, 1.19f, 0.01f) && near ((float) m.library[1]->duration, 1.99f, 0.01f),
                       "durations 1.19 s and 1.99 s (" + String (m.library[0]->duration, 2) + ", " + String (m.library[1]->duration, 2) + ")");
                check (m.spaceSample (0) == m.library[0].get(), "the first loaded goes to the active space (A)");
                check (m.spaceSample (1) == m.library[1].get(), "the next one to the space with no sound (B)");
                check (! m.isPlaying(), "starts stopped");
                check (render (20, *proc) < 1.0e-9f, "stopped: silence");
                // the default layout = the parameters (decision 16, DESIGN §3)
                bool layout = true;
                for (int s = 0; s < NUM_SPACES; ++s)
                    for (int b = 0; b < NUM_BOXES; ++b)
                    {
                        const auto p = m.boxPos (s, b);
                        layout &= near (p.x, kBoxes[b].defX[s], 1e-5f) && near (p.y, kBoxes[b].defY[s], 1e-5f);
                    }
                check (layout, "boxes in the default layout");
                check (near (m.spaceParam (0, Dur), 0.1108f, 0.0005f), "A grain duration 0.111 s (" + String (m.spaceParam (0, Dur), 4) + ")");
                check (near (m.spaceParam (0, TrigRate), 7.746f, 0.01f), "A trigger rate 7.75 /s");
                check (near (m.spaceParam (0, Rate), 1.0f, 1e-5f) && near (m.spaceParam (1, Rate), 1.0f, 1e-5f), "rate 1 in both spaces");
                check (near (m.spaceParam (1, Centre), 0.70f, 1e-5f), "B position 70 %");
                auto* p = m.parameter (paramId (0, Dur));
                check (p != nullptr && p->getName (64) == "A Grain duration" && p->getCurrentValueAsText() == "0.111 s",
                       "host parameter \"A Grain duration\" shows 0.111 s (" + (p != nullptr ? p->getCurrentValueAsText() : String()) + ")");
                check (proc->getParameters().size() == 2 * (kNumParams + 5) + 3, "parameters: 2 x (17 + region + On + grid + scale) + play + volume + limiter ("
                       + String (proc->getParameters().size()) + ")");
                m.setPlaying (true);
                const float rms = render (60, *proc);
                check (rms > 0.005f, "Play: both spaces sound (rms " + String (rms, 3) + ")");
                int most = 0;
                for (int k = 0; k < 40; ++k) { render (1, *proc); most = std::max (most, m.grainsInUse()); }
                check (most > 0, "grains in use (at most " + String (most) + ")");
                field.tickMarks();
                check (field.numMarks() > 0, "the grains draw marks on the field (" + String (field.numMarks()) + ")");
                ++step; return;
            }
            case 1:
            {
                // a selection and a region on B, for the screenshot
                m.selectOnly (boxKey (0, 0));
                m.setRegion (1, 0.2f, 0.8f);
                render (40, *proc);
                step = 100; return;
            }
            case 100:
            {
                // let the editor's timers catch up (top bar, panel, marks) before the screenshot
                render (3, *proc);
                if (++waited < 25) return;
                waited = 0;
                field.repaint();
                snapshot ("editor.png");
                snapshot ("editor@2x.png", 2.0f);
                check (m.background[0] != m.background[1], "the two halves have different default colours");
                check (insp.gridBox.getSelectedId() == 1 && ! insp.scaleBox.isEnabled(), "pitch grid Off by default, scale menu disabled");
                step = 2; return;
            }
            case 2:
            {
                // ---- keys
                editor->keyPressed (KeyPress (KeyPress::spaceKey, {}, ' '));
                check (! m.isPlaying(), "Space stops");
                editor->keyStateChanged (false);
                editor->keyPressed (KeyPress (KeyPress::spaceKey, {}, ' '));
                m.setPlaying (true);
                m.setActiveSpace (0);
                editor->keyPressed (KeyPress (KeyPress::tabKey));
                check (m.activeSpace == 1, "Tab: space B active");
                editor->keyPressed (KeyPress ('3', {}, '3'));
                check (m.selected == std::set<int> { boxKey (1, 2) }, "3: the Red box of B");
                editor->keyPressed (KeyPress ('0', {}, '0'));
                check (m.selected == std::set<int> { boxKey (1, 9) }, "0: the Teal box of B");
                editor->keyPressed (KeyPress (KeyPress::tabKey));
                check (m.activeSpace == 0, "Tab again: A");
                editor->keyPressed (KeyPress ('1', {}, '1'));
                const auto o = m.boxPos (0, 0);
                const float dur0 = m.spaceParam (0, Dur);
                editor->keyPressed (KeyPress (KeyPress::rightKey));
                check (near (m.boxPos (0, 0).x, o.x + 0.01f, 1e-4f) && m.spaceParam (0, Dur) > dur0, "right arrow: +0.01, the duration follows");
                editor->keyPressed (KeyPress (KeyPress::upKey, ModifierKeys::shiftModifier, 0));
                check (near (m.boxPos (0, 0).y, o.y + 0.05f, 1e-4f), "Shift+up: +0.05");
                editor->keyPressed (KeyPress ('a', ModifierKeys::ctrlModifier, 'a'));
                bool allA = (int) m.selected.size() == NUM_BOXES;
                for (int k : m.selected) allA &= keySpace (k) == 0;
                check (allA, "Ctrl+A: the ten boxes of the active space");
                editor->keyPressed (KeyPress ('g', {}, 'g'));
                check (! m.guidesVisible, "G hides the guides");
                snapshot ("editor_noguides.png");
                editor->keyPressed (KeyPress ('g', {}, 'g'));
                check (m.guidesVisible, "G shows them again");
                // ---- full screen (guide §3): only the field; V / F11 / Esc; the first Esc keeps the sound
                {
                    auto& bar = editor->getTopBar();
                    check (bar.fullScreenButtonShown(), "Full Screen button in the top bar at 1280 px");
                    editor->keyPressed (KeyPress ('v', {}, 'v'));
                    editor->keyPressed (KeyPress ('v', {}, 'v'));   // auto-repeat of the held key
                    check (editor->isFullScreen() && ! bar.isVisible() && ! editor->getInspector().isVisible()
                               && field.getBounds() == editor->getLocalBounds(),
                           "V: full screen, only the field, held V ignored (" + field.getBounds().toString() + ")");
                    editor->keyStateChanged (false);   // released
                    check (editor->getToast().isVisible() && editor->getToast().text.startsWith ("Full screen"), "a toast says how to come back");
                    editor->updateExitButton ({ editor->getWidth() / 2, 400 }, false);
                    check (! editor->exitButtonShown(), "Exit Full Screen hidden with the pointer away from the top");
                    editor->updateExitButton ({ editor->getWidth() / 2, 30 }, false);
                    check (editor->exitButtonShown(), "shown with the pointer within 60 px of the top");
                    snapshot ("editor_fullscreen.png");
                    editor->updateExitButton ({ editor->getWidth() / 2, 30 }, true);
                    check (! editor->exitButtonShown(), "hidden while something is dragged");
                    editor->keyPressed (KeyPress ('h', {}, 'h'));
                    check (editor->getHelp().isVisible() && editor->getHelp().getBounds() == editor->getLocalBounds(), "Help works in full screen");
                    editor->keyPressed (KeyPress (KeyPress::escapeKey));
                    editor->keyPressed (KeyPress (KeyPress::escapeKey));   // auto-repeat of the held key
                    check (! editor->getHelp().isVisible() && editor->isFullScreen(), "Esc closes the help first, and held it does no more");
                    editor->keyStateChanged (false);   // released
                    m.selectOnly (boxKey (0, 0));
                    editor->keyPressed (KeyPress (KeyPress::escapeKey));
                    editor->keyStateChanged (false);
                    check (m.selected.size() == 1, "Esc leaves full screen with the selection kept");
                    m.clearSelection();
                    check (! editor->isFullScreen() && m.isPlaying() && bar.isVisible() && editor->getInspector().isVisible()
                               && field.getY() == 44 && field.getRight() < editor->getInspector().getX(),
                           "Esc leaves full screen, the sound goes on, the bar and the panel are back");
                    editor->keyPressed (KeyPress (KeyPress::F11Key));
                    check (editor->isFullScreen(), "F11: full screen");
                    editor->keyStateChanged (false);
                    editor->keyPressed (KeyPress (KeyPress::F11Key));
                    check (! editor->isFullScreen(), "F11 again: back");
                    editor->keyStateChanged (false);
                    editor->keyPressed (KeyPress ('v', {}, 'v'));
                    editor->keyStateChanged (false);
                    editor->keyPressed (KeyPress ('v', {}, 'v'));
                    editor->keyStateChanged (false);
                    check (! editor->isFullScreen() && ! editor->exitButtonShown(), "V again: back");
                    // narrow windows: the numbers go, the buttons stay, and nothing is over anything else (guide §3)
                    String over;
                    int seen = 0;
                    for (int w = 1280; w >= 830; w -= 5)
                    {
                        bar.setSize (w, bar.getHeight());
                        int shown = 0;
                        for (auto* c : bar.getChildren()) if (c->isVisible()) ++shown;
                        if (shown != seen) { seen = shown; over << (over.isEmpty() ? "" : ", ") << w << " px: " << shown; }
                        for (int i = 0; i < bar.getNumChildComponents(); ++i)
                            for (int j = 0; j < i; ++j)
                            {
                                auto *a = bar.getChildComponent (i), *b = bar.getChildComponent (j);
                                if (a->isVisible() && b->isVisible() && a->getBounds().intersects (b->getBounds())) over << " OVER at " << w;
                            }
                        for (auto* c : bar.getChildren()) if (c->isVisible() && (c->getX() < 130 || c->getRight() > w)) over << " OUT at " << w;
                        if (! bar.fullScreenButtonShown()) over << " NO FULL SCREEN at " << w;
                    }
                    check (! over.contains ("OVER") && ! over.contains ("OUT") && ! over.contains ("NO"), "the top bar down to 830 px (parts shown from " + over + ")");
                    editor->setSize (1000, 600);
                    snapshot ("bar_1000@2x.png", 2.0f);
                    editor->setSize (860, 600);
                    snapshot ("bar_860@2x.png", 2.0f);
                    editor->setSize (1280, 820);
                    // icons without text, with a tooltip and a title
                    ixi::ui::StyledButton* panelButton = nullptr;
                    ixi::ui::StyledButton* fullButton = nullptr;
                    for (auto* c : bar.getChildren())
                        if (auto* b = dynamic_cast<ixi::ui::StyledButton*> (c))
                        {
                            if (b->getTitle().endsWith ("Panel")) panelButton = b;
                            if (b->getTitle() == "Full Screen") fullButton = b;
                        }
                    check (panelButton != nullptr && fullButton != nullptr && panelButton->getButtonText().isEmpty() && fullButton->getButtonText().isEmpty()
                               && panelButton->getWidth() == 32 && fullButton->getWidth() == 32 && panelButton->getRight() < fullButton->getX(),
                           "Panel and Full Screen: icons without text, the last two of the bar");
                    if (panelButton != nullptr)
                    {
                        const String was = panelButton->getTooltip();
                        panelButton->onClick();
                        check (was == "Hide the panel" && panelButton->getTooltip() == "Show the panel" && ! editor->getInspector().isVisible(), "the panel button hides the panel, and its tooltip follows");
                        snapshot ("bar_hidden@2x.png", 2.0f);
                        panelButton->onClick();
                        check (editor->getInspector().isVisible() && panelButton->getTitle() == "Hide Panel", "and shows it again");
                        snapshot ("bar_shown@2x.png", 2.0f);
                    }
                    editor->setSize (1280, 820);
                }
                editor->keyPressed (KeyPress ('h', {}, 'h'));
                check (editor->getHelp().isVisible(), "H opens the help");
                snapshot ("help.png");
                editor->keyPressed (KeyPress (KeyPress::escapeKey));
                check (! editor->getHelp().isVisible() && m.isPlaying(), "Esc closes it (and only that)");
                {
                    // ---- Esc: one step back, never stops the sound (guide §3, decision 35)
                    auto esc = [&] { editor->keyStateChanged (false); editor->keyPressed (KeyPress (KeyPress::escapeKey)); };
                    const int a = boxKey (0, 0), b = boxKey (0, 6);
                    m.setSelection ({ a, b });
                    const auto p0 = m.boxPos (0, 0), p6 = m.boxPos (0, 6);
                    const auto from = field.boxCentre (a);
                    field.mouseDown (mouseAt (field, from));
                    field.mouseDrag (mouseAt (field, from.translated (30, -40)));
                    const bool went = m.boxPos (0, 0).getDistanceFrom (p0) > 0.02f && m.boxPos (0, 6).getDistanceFrom (p6) > 0.02f;
                    esc();
                    field.mouseDrag (mouseAt (field, from.translated (60, -40)));   // the button is still down
                    field.mouseUp (mouseAt (field, from.translated (60, -40)));
                    check (went && m.boxPos (0, 0).getDistanceFrom (p0) < 1e-4f && m.boxPos (0, 6).getDistanceFrom (p6) < 1e-4f && m.selected.size() == 2,
                           "Esc cancels a drag: the boxes go back, still selected");
                    field.mouseDown (mouseAt (field, emptyPoint (field, 0)));
                    field.mouseDrag (mouseAt (field, emptyPoint (field, 0).translated (900, 700)));
                    const bool framed = m.selected.size() > 2;
                    esc();
                    field.mouseUp (mouseAt (field, emptyPoint (field, 0)));
                    check (framed && m.selected == std::set<int> { a, b }, "Esc cancels a frame: the selection there was");
                    esc();
                    check (m.selected.empty(), "Esc clears the selection");
                    for (int i = 0; i < 4; ++i) esc();
                    render (20, *proc);
                    check (m.isPlaying() && render (40, *proc) > 1.0e-4f, "Esc again and again: it goes on sounding");
                    editor->keyStateChanged (false);
                }
                m.togglePlay();
                render (4, *proc);
                const float rms = render (4, *proc);
                check (rms < 1.0e-6f, "stopped: silence after the 30 ms fade (rms " + String (rms, 7) + ")");
                m.setPlaying (true);
                ++step; return;
            }
            case 3:
            {
                // ---- mouse
                m.clearSelection();
                const auto b5 = field.boxCentre (boxKey (1, 4));   // Blue of B
                field.mouseDown (mouseAt (field, b5));
                field.mouseUp (mouseAt (field, b5));
                check (m.selected == std::set<int> { boxKey (1, 4) } && m.activeSpace == 1, "click selects a box and makes its space active");
                const auto a1 = field.boxCentre (boxKey (0, 0));
                field.mouseDown (mouseAt (field, a1, ModifierKeys::shiftModifier));
                field.mouseUp (mouseAt (field, a1, ModifierKeys::shiftModifier));
                check (m.selected == std::set<int> { boxKey (1, 4), boxKey (0, 0) }, "Shift+click adds a box of the other space");
                // a group dragged far to the right: each box stops at the edge of its own half
                field.mouseDown (mouseAt (field, a1));
                const auto pos = field.draggedPositions ({ 5000.0f, 0.0f });
                field.mouseUp (mouseAt (field, a1));
                bool clamped = pos.size() == 2;
                for (auto& [k, pt] : pos) clamped &= near (pt.x, 1.0f, 1e-6f);
                check (clamped, "a dragged group: every box clamped inside its own half");
                // a real drag: the box and its parameters follow
                m.selectOnly (boxKey (0, 0));
                const auto from = m.boxPos (0, 0);
                const auto c0 = field.boxCentre (boxKey (0, 0));
                const auto r = field.halfBounds (0).reduced (FieldComponent::BOX_PX * 0.5f);
                const ModifierKeys left (ModifierKeys::leftButtonModifier);
                field.mouseDown (mouseAt (field, c0, left));
                field.mouseDrag (mouseAt (field, c0 + Point<float> (r.getWidth() * 0.1f, -r.getHeight() * 0.1f), left));
                field.mouseUp (mouseAt (field, c0 + Point<float> (r.getWidth() * 0.1f, -r.getHeight() * 0.1f)));
                const auto to = m.boxPos (0, 0);
                check (near (to.x, from.x + 0.1f, 0.01f) && near (to.y, from.y + 0.1f, 0.01f), "drag moves the box (x +0.1, y +0.1)");
                check (near (m.spaceParam (0, Dur), mapParam (Dur, to.x), 1e-4f), "and the grain duration follows the box");
                check (field.boxAt (field.boxCentre (boxKey (0, 0))) == boxKey (0, 0), "boxAt finds it at its new place");
                // double-click on the background of a half: that space off / on (decision 37)
                const auto eb = emptyPoint (field, 1);
                auto twice = [&] (Point<float> p1, Point<float> p2, int clicks = 2)
                {
                    for (auto p : { p1, p2 }) { field.mouseDown (mouseAt (field, p, left)); field.mouseUp (mouseAt (field, p, left)); }
                    const auto e = mouseAt (field, p2, left);
                    field.mouseDoubleClick (MouseEvent (e.source, p2, left, 1.0f, 0, 0, 0, 0, &field, &field, e.eventTime, p2, e.eventTime, clicks, false));
                };
                twice (eb, eb);
                check (! m.isSpaceOn (1), "double-click on B's background: B off");
                render (10, *proc);
                check (m.engineGrains (1) == 0, "B off: its grains are gone");
                snapshot ("editor_b_off.png");
                twice (eb, eb, 3);
                check (! m.isSpaceOn (1), "a third click does not count as another double-click");
                twice (eb, eb);
                check (m.isSpaceOn (1), "double-click again: B on");
                const auto onBox = field.boxCentre (boxKey (1, 4));
                twice (onBox, onBox);
                twice (onBox, eb);
                check (m.isSpaceOn (1), "a double-click on a box, or with one click on it, does not switch the space off");

                // ---- right button (decision 37): menu at mouse up, copy by dragging
                {
                    const auto right = ModifierKeys (ModifierKeys::rightButtonModifier);
                    const auto rightShift = ModifierKeys (ModifierKeys::rightButtonModifier | ModifierKeys::shiftModifier);
                    const auto pa = emptyPoint (field, 0), pb = eb;
                    auto texts = [] (const PopupMenu& menu)
                    {
                        StringArray t;
                        for (PopupMenu::MenuItemIterator it (menu); it.next();)
                        {
                            const auto& i = it.getItem();
                            t.add (i.isSeparator ? "-" : i.text + (i.isEnabled || i.isSectionHeader ? "" : " (off)"));
                        }
                        return t.joinIntoString ("|");
                    };
                    const String menuB = String::fromUTF8 ("Space B|turn off|import sound\xe2\x80\xa6|sound|copy sound to space A|copy all to space A|-|stop");
                    check (texts (field.spaceMenu (1)) == menuB, "menu of B: " + texts (field.spaceMenu (1)));

                    auto numMenus = [] { return ModalComponentManager::getInstance()->getNumModalComponents(); };
                    int menus = numMenus();
                    auto menuOpened = [&] { const int was = menus; menus = numMenus(); return menus > was; };
                    m.setActiveSpace (0);
                    field.mouseDown (mouseAt (field, pb, right));
                    check (m.isSpaceOn (1) && ! menuOpened(), "right press: nothing yet");
                    field.mouseUp (mouseAt (field, pb, right));
                    check (m.isSpaceOn (1) && m.activeSpace == 1 && menuOpened(), "right click: the menu of B, at mouse up; B stays on");

                    field.spaceMenuChosen (1, FieldComponent::mOnOff);
                    check (! m.isSpaceOn (1) && texts (field.spaceMenu (1)).contains ("|turn on|"), "turn off, and then it says turn on");
                    field.spaceMenuChosen (1, FieldComponent::mPlay);
                    check (m.isPlaying(), "a menu that said play does not stop what the host started meanwhile");
                    field.spaceMenuChosen (1, FieldComponent::mStop);
                    check (! m.isPlaying() && texts (field.spaceMenu (1)).endsWith ("|play"), "stop, and then it says play");
                    field.spaceMenuChosen (1, FieldComponent::mPlay);
                    check (m.isPlaying(), "play");

                    PopupMenu::dismissAllActiveMenus();
                    menus = numMenus();
                    // everything of A and B, to see what a copy changes
                    auto boxes = [&] (int s) { String t; for (int b = 0; b < NUM_BOXES; ++b) t << m.boxPos (s, b).toString() << ";"; return t; };
                    const ValueTree before = proc->apvts.copyState();
                    const auto sound0 = m.spaceSampleId;
                    const int otherSound = m.library.size() > 1 ? (m.library[0]->id == sound0[1] ? m.library[1]->id : m.library[0]->id) : 0;
                    check (otherSound > 0, "two sounds in the library for the copies");
                    m.setSpaceSample (0, otherSound);
                    m.setRegion (0, 0.2f, 0.6f);
                    m.setPitchGrid (0, ixi::PitchGrid::Scale);
                    m.setScale (0, 3);
                    auto paramsOf = [&] (int s) { String t; for (int p = 0; p < kNumParams; ++p) t << String (m.spaceParam (s, p), 5) << ";"; return t; };
                    const String paramsB = paramsOf (1);
                    const String boxesA = boxes (0), boxesB = boxes (1);
                    check (boxesA != boxesB, "the two spaces have different boxes");

                    field.mouseDown (mouseAt (field, pa, right));
                    field.mouseDrag (mouseAt (field, pa.translated (30, 0), right));
                    check (field.copyLabel().isEmpty(), "right drag inside the half: nothing to copy");
                    field.mouseUp (mouseAt (field, pa.translated (30, 0), right));
                    check (m.spaceSampleId[1] == sound0[1] && ! menuOpened(), "let go there: no copy, no menu");
                    field.mouseDown (mouseAt (field, pa, right));
                    field.mouseDrag (mouseAt (field, pb, right));
                    editor->keyStateChanged (false);
                    editor->keyPressed (KeyPress (KeyPress::escapeKey));
                    editor->keyStateChanged (false);
                    field.mouseUp (mouseAt (field, pb, right));
                    check (m.spaceSampleId[1] == sound0[1] && ! menuOpened(), "Esc cancels a copy");

                    field.mouseDown (mouseAt (field, pa, right));
                    field.mouseDrag (mouseAt (field, pb, right));
                    check (field.copyLabel() == "copy sound", "over the other half the label says copy sound");
                    snapshot ("copy_sound@2x.png", 2.0f);
                    field.mouseDrag (mouseAt (field, pb, rightShift));
                    check (field.copyLabel() == "copy all", "with Shift: copy all");
                    field.mouseDrag (mouseAt (field, pb, right));
                    field.mouseUp (mouseAt (field, pb, right));
                    check (m.spaceSampleId[1] == otherSound && m.region (1) == m.region (0) && boxes (1) == boxesB && m.pitchGrid (1) == ixi::PitchGrid::Off
                               && ! m.isSpaceOn (1), "copy sound: the sample and the region; not the boxes, the grid or On / Off");
                    check (editor->getToast().text == "Sound of space A (" + m.spaceSampleName (0) + ") copied to space B.", "toast: " + editor->getToast().text);

                    field.mouseDown (mouseAt (field, pa, right));
                    field.mouseDrag (mouseAt (field, pb, rightShift));
                    field.mouseUp (mouseAt (field, pb, right));   // Shift let go with the button: what the label said
                    check (boxes (1) == boxesA && m.pitchGrid (1) == ixi::PitchGrid::Scale && m.scaleIndex (1) == 3 && ! m.isSpaceOn (1) && boxes (0) == boxesA,
                           "copy all: also the boxes and the grid; B still off");
                    check (editor->getToast().text == "Space A copied to space B.", "toast: " + editor->getToast().text);

                    proc->apvts.replaceState (before);
                    m.setSpaceSample (0, sound0[0]);
                    m.setSpaceSample (1, sound0[1]);
                    m.setSpaceOn (1, true);
                    check (paramsOf (1) == paramsB, "back to how it was");
                }
                // a frame from the top left of A to the bottom right of B: boxes of both spaces
                const auto ea = emptyPoint (field, 0);
                field.mouseDown (mouseAt (field, ea, left));
                check (m.selected.empty() && m.activeSpace == 0, "click on empty space: deselects, A active");
                field.mouseDrag (mouseAt (field, { (float) field.getWidth() - 2.0f, (float) field.getHeight() - 2.0f }, left));
                field.mouseUp (mouseAt (field, { (float) field.getWidth() - 2.0f, (float) field.getHeight() - 2.0f }));
                check ((int) m.selected.size() == NUM_SPACES * NUM_BOXES, "frame over both halves selects every box ("
                       + String ((int) m.selected.size()) + ")");
                m.clearSelection();
                field.mouseMove (mouseAt (field, field.boxCentre (boxKey (0, 0))));
                check (field.getTooltip().contains ("Orange") && field.getTooltip().contains ("Grain duration"),
                       "tooltip: " + field.getTooltip());
                field.mouseMove (mouseAt (field, field.boxCentre (boxKey (0, 2))));
                check (field.getTooltip().contains ("Rate") && ! field.getTooltip().contains ("Position"), "unused axis left out: " + field.getTooltip());
                // ---- pitch grid of a space (decision 23): the Red box of A snaps, B stays free
                m.setActiveSpace (0);
                insp.gridBox.setSelectedId ((int) ixi::PitchGrid::Scale + 1, sendNotificationSync);
                insp.scaleBox.setSelectedId (1, sendNotificationSync);   // Chromatic
                check (m.pitchGrid (0) == ixi::PitchGrid::Scale && m.scaleIndex (0) == 0 && m.pitchGrid (1) == ixi::PitchGrid::Off
                       && insp.scaleBox.isEnabled(), "Grid menu: A on Scale (chromatic), B Off");
                {
                    const auto red = field.boxCentre (boxKey (0, 2));
                    const auto pxPerRate = (field.halfBounds (0).getHeight() - FieldComponent::BOX_PX) / 4.0f;
                    field.mouseDown (mouseAt (field, red));
                    field.mouseDrag (mouseAt (field, red.translated (0, -0.06f * pxPerRate)));   // rate 1 -> 1.06
                    field.mouseUp (mouseAt (field, red.translated (0, -0.06f * pxPerRate)));
                    check (near (m.spaceParam (0, Rate), std::exp2 (1.0f / 12.0f), 1e-4f), "dragged Red A lands on a semitone: "
                           + String (m.spaceParam (0, Rate), 4));
                    m.selectOnly (boxKey (0, 2));
                    editor->keyPressed (KeyPress (KeyPress::upKey));
                    check (near (m.spaceParam (0, Rate), std::exp2 (2.0f / 12.0f), 1e-4f), "arrow up: the next semitone");
                    m.setScale (0, ixi::kDefaultScale);
                    field.invalidateGuides();
                    snapshot ("editor_scale.png");
                    m.setPitchGrid (0, ixi::PitchGrid::Harmonic);
                    editor->keyPressed (KeyPress (KeyPress::downKey));
                    check (near (m.spaceParam (0, Rate), 1.0f, 1e-4f), "Harmonic, arrow down: the next k / 8 (1)");
                    const auto redB = field.boxCentre (boxKey (1, 2));
                    field.mouseDown (mouseAt (field, redB));
                    field.mouseDrag (mouseAt (field, redB.translated (0, -0.06f * pxPerRate)));
                    field.mouseUp (mouseAt (field, redB.translated (0, -0.06f * pxPerRate)));
                    check (near (m.spaceParam (1, Rate), 1.06f, 0.01f), "Red B moves freely (B's grid is Off): " + String (m.spaceParam (1, Rate), 4));
                    m.setActiveSpace (1);
                    check (insp.gridBox.getSelectedId() == 1, "the Grid menu shows the active space's grid (B: Off)");
                    m.setActiveSpace (0);
                    field.invalidateGuides();
                    snapshot ("editor_grid.png");
                    m.setPitchGrid (0, ixi::PitchGrid::Cents);
                    field.invalidateGuides();
                    snapshot ("editor_cents.png");
                    snapshot ("editor_cents@2x.png", 2.0f);
                    m.setPitchGrid (0, ixi::PitchGrid::Off);
                    m.setParam (paramId (0, Rate), 1.0f);
                    m.setParam (paramId (1, Rate), 1.0f);
                    m.clearSelection();
                }
                ++step; return;
            }
            case 4:
            {
                // ---- host automation moves the box
                auto* p = m.parameter (paramId (1, Amp));
                p->beginChangeGesture();
                p->setValueNotifyingHost (0.25f);
                p->endChangeGesture();
                check (near (m.boxPos (1, 6).y, 0.25f, 1e-6f) && near (m.spaceParam (1, Amp), 0.225f, 1e-4f),
                       "automation of B Amplitude moves the Yellow box");
                // the space card follows the active space
                m.setActiveSpace (0);
                check (insp.spaceSeg.getSelected() == 0 && insp.sampleBox.getText() == "amiu", "SPACE card shows A: amiu");
                m.setActiveSpace (1);
                check (insp.spaceSeg.getSelected() == 1 && insp.sampleBox.getText() == "hole", "SPACE card shows B: hole");
                insp.sampleBox.setSelectedItemIndex (0, sendNotificationSync);
                check (m.spaceSample (1) == m.library[0].get(), "Sample menu: B plays amiu");
                insp.sampleBox.setSelectedItemIndex (1, sendNotificationSync);
                // the region of B
                const auto [s0, e0] = m.region (1);
                check (near (s0, 0.2f) && near (e0, 0.8f), "B region 20 % - 80 %");
                check (near (proc->apvts.getRawParameterValue ("b_clipStart")->load(), 0.2f), "region = host parameters");
                {
                    // the Region (guide template, as Lauki): its editor shows B's region; a drag and Full act on B
                    auto& ed = insp.region.editor;
                    check (near (ed.start(), 0.2f) && near (ed.end(), 0.8f), "Region editor shows B's region");
                    ed.onGestureStart(); ed.onChange (0.3f, 0.7f); ed.onGestureEnd();
                    check (near (m.region (1).first, 0.3f) && near (m.region (1).second, 0.7f), "Region drag sets B's region");
                    ed.reset();
                    check (near (m.region (1).first, 0.0f) && near (m.region (1).second, 1.0f), "Full / double-click: the whole sound");
                    check (near (m.region (0).first, 0.0f) && near (m.region (0).second, 1.0f), "and A untouched");
                    m.setRegion (1, 0.2f, 0.8f);
                    insp.tick();
                    check (near (ed.start(), 0.2f) && near (ed.end(), 0.8f), "Region editor follows the model (host)");
                }
                ++step; return;
            }
            case 5:
            {
                // ---- session round trip
                m.selectOnly (boxKey (0, 4));
                m.moveBoxes ({ { boxKey (0, 4), { 0.9f, 0.6f } }, { boxKey (1, 2), { 0.15f, 0.3f } } });   // Blue A; Red B (x unused)
                m.setSpaceOn (1, false);
                m.background[1] = Colour (0xff223344);
                m.grainMarks = false;
                m.setPitchGrid (1, ixi::PitchGrid::Scale);
                m.setScale (1, 1);
                m.setParam ("masterVolume", -6.0f);
                render (10, *proc);
                savedSession = m.toSessionJson();
                m.newSession();
                render (2, *proc);
                bool layout = true;
                for (int s = 0; s < NUM_SPACES; ++s)
                    for (int b = 0; b < NUM_BOXES; ++b)
                        layout &= near (m.boxPos (s, b).x, kBoxes[b].defX[s], 1e-5f) && near (m.boxPos (s, b).y, kBoxes[b].defY[s], 1e-5f);
                check (layout && m.library.size() == 2, "new session: the default layout, the library kept");
                check (m.isSpaceOn (1) && near (m.region (1).first, 0.0f) && near (m.region (1).second, 1.0f), "new session: B on, whole sound");
                check (m.isPlaying(), "new session does not stop play");
                check (m.background[0] == DEFAULT_BACKGROUND[0] && m.background[1] == DEFAULT_BACKGROUND[1] && m.grainMarks && m.guidesVisible
                           && m.pitchGrid (1) == ixi::PitchGrid::Off && m.scaleIndex (1) == ixi::kDefaultScale && near (m.param ("masterVolume"), 0.0f),
                       "new session: the default settings (colours, grids, grain marks, master volume)");
                check (m.applySessionJson (savedSession, {}), "session applies");
                check (near (m.boxPos (0, 4).x, 0.9f, 1e-3f) && near (m.spaceParam (0, Centre), 0.9f, 1e-3f), "Blue A restored (and its parameter)");
                check (near (m.boxPos (1, 2).x, 0.15f, 1e-3f), "unused axis restored (Red B x)");
                check (! m.isSpaceOn (1) && near (m.region (1).first, 0.2f, 1e-3f), "B off and its region restored");
                check (m.spaceSample (0)->name == "amiu" && m.spaceSample (1)->name == "hole", "each space its sound");
                check (m.background[1] == Colour (0xff223344) && m.background[0] == DEFAULT_BACKGROUND[0] && ! m.grainMarks
                       && near (m.param ("masterVolume"), -6.0f, 0.05f), "settings restored (background of B, grain marks, master volume)");
                check (m.pitchGrid (1) == ixi::PitchGrid::Scale && m.scaleIndex (1) == 1 && m.pitchGrid (0) == ixi::PitchGrid::Off,
                       "pitch grid restored per space (B: Scale, Major)");
                {
                    // a v0.1.0 session: one top-level background for both halves
                    auto old = JSON::parse (JSON::toString (savedSession));
                    old.getDynamicObject()->setProperty ("backgroundColor", "#102030");
                    for (auto& sp : *old["spaces"].getArray()) sp.getDynamicObject()->removeProperty ("backgroundColor");
                    m.applySessionJson (old, {});
                    check (m.background[0] == Colour (0xff102030) && m.background[1] == Colour (0xff102030), "v0.1.0 session: its colour on both halves");
                    m.applySessionJson (savedSession, {});
                }
                // another app's session is refused
                auto* other = new DynamicObject();
                other->setProperty ("app", "SpinDrum");
                other->setProperty ("spaces", Array<var>());
                check (! m.store.isSessionObject (var (other)), "a SpinDrum session is refused");
                // a session file next to its sample (moved) + openFiles
                auto moved = dir.getChildFile ("moved");
                moved.createDirectory();
                hole.copyFileTo (moved.getChildFile ("hole.aif"));
                auto obj = JSON::parse (JSON::toString (savedSession));
                if (auto* arr = obj["samples"].getArray())
                    for (auto& s : *arr)
                        if (s["name"].toString() == "hole.aif") s.getDynamicObject()->setProperty ("path", "/nowhere/hole.aif");
                sessFile = moved.getChildFile ("grainbox-test.json");
                sessFile.replaceWithText (JSON::toString (obj));
                m.deleteAllSamples();
                editor->openFiles ({ sessFile });
                ++step; return;
            }
            case 6:
            {
                render (1, *proc);
                if (! waitFor (m.library.size() == 2 && ! m.isLoading(), "session samples load")) return;
                check (m.store.sessions.count ("grainbox-test.json") == 1 && m.store.selected == "grainbox-test.json",
                       "dropped session in the menu and selected");
                check (m.spaceSample (0) != nullptr && m.spaceSample (1) != nullptr && ! m.pending[0] && ! m.pending[1],
                       "both spaces linked to their sounds");
                check (File (m.spaceSample (1)->path).getParentDirectory().getFileName() == "moved",
                       "a sample that moved is found next to the session file");
                // ---- plugin state round trip
                m.setSpaceOn (1, true);
                m.moveBoxes ({ { boxKey (1, 0), { 0.3f, 0.7f } } });
                m.setActiveSpace (1);
                m.setRecGainDb (RecSource::Input2, -3.5f);
                editor->getInspector().content.setCardOpen (Model::FoldSampling, true);
                editor->getInspector().content.setCardOpen (Model::FoldSettings, false);
                m.setRecGainDb (RecSource::InputPlusOutput, 9.0f);
                proc->getStateInformation (state);
                proc2 = std::make_unique<GrainBoxProcessor>();
                proc2->prepareToPlay (44100, 256);
                proc2->setStateInformation (state.getData(), (int) state.getSize());
                ++step; return;
            }
            case 7:
            {
                auto& m2 = proc2->model;
                if (! waitFor (m2.library.size() == 2 && ! m2.isLoading(), "state samples load")) return;
                bool boxes = true;
                for (int s = 0; s < NUM_SPACES; ++s)
                    for (int b = 0; b < NUM_BOXES; ++b)
                        boxes &= m.boxPos (s, b).getDistanceFrom (m2.boxPos (s, b)) < 1e-4f;
                check (boxes, "state: every box at its place (also the unused axes)");
                check (m2.isPlaying() && m2.isSpaceOn (1), "state: play, B on");
                check (m2.background[1] == Colour (0xff223344) && m2.background[0] == DEFAULT_BACKGROUND[0], "state: the backgrounds");
                check (m2.pitchGrid (1) == ixi::PitchGrid::Scale && m2.scaleIndex (1) == 1, "state: B's pitch grid");
                check (near (m2.recGainDb (RecSource::Input2), -3.5f) && near (m2.recGainDb (RecSource::InputPlusOutput), 9.0f)
                           && near (m2.recGainDb (RecSource::Output), kRecOutputLossDb) && near (m2.recGainDb (RecSource::Input1), 0.0f),
                       "state: the SAMPLING Gain of each source");
                check (m2.cardOpen[Model::FoldSampling] && ! m2.cardOpen[Model::FoldSessions] && ! m2.cardOpen[Model::FoldSettings],
                       "state: the folding cards as they were left");
                editor->getInspector().content.setCardOpen (Model::FoldSampling, false);
                editor->getInspector().content.setCardOpen (Model::FoldSettings, true);
                m.setRecGainDb (RecSource::Input2, 0.0f);
                m.setRecGainDb (RecSource::InputPlusOutput, kRecOutputLossDb);
                check (m2.activeSpace == 1, "state: the active space");
                check (m2.store.sessions.count ("grainbox-test.json") == 1, "state: the session menu");
                check (m2.spaceSample (0) != nullptr && m2.spaceSample (0)->name == "amiu"
                       && m2.spaceSample (1) != nullptr && m2.spaceSample (1)->name == "hole", "state: each space's sound");
                check (near (m2.region (1).first, 0.2f, 1e-3f), "state: the region");
                AudioBuffer<float> b2 (2, 256);
                double sum = 0;
                for (int k = 0; k < 200; ++k) { b2.clear(); proc2->processBlock (b2, midi); for (int i = 0; i < 256; ++i) sum += std::abs (b2.getSample (0, i)); }
                check (sum > 1.0, "state: the restored spaces play");
                proc2.reset();
                ++step; return;
            }
            case 8:
            {
                // ---- delete a sample: a space that used it takes the next one
                const int aid = m.spaceSampleId[0];
                m.deleteSample (aid);
                check (m.library.size() == 1 && m.spaceSampleId[0] == m.library[0]->id, "delete amiu: A takes hole");
                render (20, *proc);
                // a stereo file is mixed to mono (here L = -R: silence)
                m.importAudioFiles ({ stereo });
                ++step; return;
            }
            case 9:
            {
                if (! waitFor (m.library.size() == 2 && ! m.isLoading(), "stereo load")) return;
                const auto* st = m.library.back().get();
                float mx = 0;
                for (float v : st->data->mono) mx = std::max (mx, std::abs (v));
                check (st->name == "stereo" && mx < 1e-4f, "stereo file mixed to mono (L + R)");
                // ---- SAMPLING the output: the recording goes to the active space
                m.setActiveSpace (0);
                m.setSpaceSample (0, m.library[0]->id);
                m.setRecSource (RecSource::Output);
                m.startRecorder();
                check (m.isRecorderActive(), "sampling starts");
                render (100, *proc);
                m.stopRecorder();
                ++step; return;
            }
            case 10:
            {
                if (! waitFor (m.library.size() == 3, "recording loaded")) return;
                check (m.library.back()->name == "rec-001", "recording rec-001 in the library");
                check (m.spaceSample (0) != nullptr && m.spaceSample (0)->name == "rec-001", "and in the active space (A)");
                check (m.library.back()->duration > 0.9, "about 1 s long (" + String (m.library.back()->duration, 2) + ")");
                {
                    // SAMPLING Gain: with the default boxes the output's recording keeps the sound's level (within 2 dB)
                    auto rmsDb = [] (const SampleItem& it)
                    {
                        double e = 0;
                        for (float v : it.data->mono) e += (double) v * v;
                        return 20.0 * std::log10 (std::max (1e-12, std::sqrt (e / (double) std::max<size_t> (1, it.data->mono.size()))));
                    };
                    const double a = rmsDb (*m.library[0]), b = rmsDb (*m.library.back());
                    check (std::abs (a - b) < 2.0, "the output sampled at the default Gain keeps the sound's level ("
                                                       + String (a, 1) + " / " + String (b, 1) + " dBFS)");
                }
                // ---- Rec WAV
                File out;
                String err;
                check (proc->startRecording (out, err), "Rec WAV starts " + err);
                render (40, *proc);
                check (proc->stopRecording(), "Rec WAV stops with frames written");
                {
                    // 24-bit stereo, every frame rendered while recording
                    std::unique_ptr<AudioFormatReader> rd (WavAudioFormat().createReaderFor (new FileInputStream (out), true));
                    check (rd != nullptr && rd->bitsPerSample == 24 && rd->numChannels == 2 && rd->lengthInSamples == 40 * buf.getNumSamples(),
                           "Rec WAV: 24-bit stereo, " + String (rd != nullptr ? rd->lengthInSamples : 0) + " frames");
                }
                // nothing rendered while recording (engine not running): no file, "Nothing was recorded."
                File empty;
                check (proc->startRecording (empty, err) && ! proc->stopRecording() && ! empty.existsAsFile(),
                       "Rec WAV with no frames: the empty file is deleted");
                // ---- cards that fold (guide §3): SAMPLING and SESSIONS closed the first time, SETTINGS open
                {
                    auto& ic = editor->getInspector().content;
                    check (! ic.isCardOpen (Model::FoldSampling) && ! ic.isCardOpen (Model::FoldSessions) && ic.isCardOpen (Model::FoldSettings)
                               && ! ic.samplingControlsShown() && ! ic.sessionRow.isVisible() && ic.resetBtn.isVisible(),
                           "first time: SAMPLING and SESSIONS closed, SETTINGS open (reset to default in it)");
                    check (ic.sessionsBadgeShown() && ic.sessionsBadgeText().isNotEmpty(), "SESSIONS closed: a badge with the session ("
                                                                                              + ic.sessionsBadgeText() + ")");
                    const int h0 = ic.idealHeight();
                    auto click = [&ic] (Point<int> p) { ic.mouseUp (mouseAt (ic, p.toFloat())); };
                    click (ic.foldLine (Model::FoldSampling).getCentre());
                    check (ic.isCardOpen (Model::FoldSampling) && ic.samplingControlsShown() && ic.idealHeight() > h0,
                           "a click on SAMPLING's title line opens it");
                    click (ic.foldLine (Model::FoldSessions).getCentre().translated (60, 0));
                    check (ic.isCardOpen (Model::FoldSessions) && ic.sessionRow.isVisible() && ! ic.sessionsBadgeShown(),
                           "SESSIONS opens (anywhere on its line); its badge hides");
                    snapshot ("panel_open@2x.png", 2.0f);
                    click (ic.foldLine (Model::FoldSampling).getCentre());
                    click (ic.foldLine (Model::FoldSessions).getCentre());
                    click (ic.foldLine (Model::FoldSettings).getCentre());
                    check (! ic.isCardOpen (Model::FoldSettings) && ! ic.resetBtn.isVisible() && ic.idealHeight() < h0, "SETTINGS folds too");
                    m.setRecSource (RecSource::Output);
                    editor->keyPressed (KeyPress ('r', {}, 'r'));
                    check (m.isRecorderActive() && ! ic.isCardOpen (Model::FoldSampling), "R samples with SAMPLING closed, and does not open it");
                    editor->keyStateChanged (false);
                    editor->keyPressed (KeyPress ('r', {}, 'r'));
                    click (ic.foldLine (Model::FoldSettings).getCentre());
                    check (ic.isCardOpen (Model::FoldSettings), "SETTINGS open again");
                }
                // ---- layout: the whole panel fits at the default size (3 % margin)
                const int need = editor->getInspector().content.idealHeight();
                check ((float) need <= (820.0f - 44.0f) * 0.97f, "the panel fits without scrolling at 1280x820 (" + String (need) + " px)");
                // ---- a dark background
                m.grainMarks = true;
                m.background = { Colour (0xff202020), Colour (0xff2a2f38) };
                m.notifySettings();
                render (20, *proc);
                field.tickMarks();
                field.repaint();
                snapshot ("editor_dark.png");
                m.background = { DEFAULT_BACKGROUND[0], DEFAULT_BACKGROUND[1] };
                m.notifySettings();
                m.deleteAllSamples();
                render (4, *proc);
                ++step; return;
            }
            case 11:
            {
                // ---- drop a sound on the right half: B takes it
                render (4, *proc);
                m.newSession();
                m.setActiveSpace (0);
                const auto fb = editor->getField().getBounds();
                editor->filesDropped ({ amiu.getFullPathName() }, fb.getX() + fb.getWidth() * 3 / 4, fb.getCentreY());
                ++step; return;
            }
            case 12:
            {
                if (! waitFor (m.library.size() == 1 && ! m.isLoading(), "dropped sample load")) return;
                check (m.spaceSample (1) != nullptr && m.spaceSample (1)->name == "amiu", "dropped on B: B plays it");
                check (m.spaceSample (0) != nullptr, "and A, which had none, too");
                render (30, *proc);
                check (m.grainsInUse() > 0, "dropped sound: grains sound");
                {
                    // ---- robustness (guide §6): host bypass = silence, even with the input bus on
                    for (int ch = 0; ch < buf.getNumChannels(); ++ch)
                        for (int i = 0; i < buf.getNumSamples(); ++i) buf.setSample (ch, i, 0.5f);
                    proc->processBlockBypassed (buf, midi);
                    check (! (buf.getMagnitude (0, buf.getNumSamples()) > 0.0f), "host bypass: silence (the input is not passed on)");
                    // ---- a mono output with a stereo input: the downmix on channel 0, nothing on channel 1
                    auto layout = proc->getBusesLayout();
                    auto mono = layout;
                    mono.outputBuses.getReference (0) = AudioChannelSet::mono();
                    if (! mono.inputBuses.isEmpty()) mono.inputBuses.getReference (0) = AudioChannelSet::stereo();
                    proc->releaseResources();
                    const bool ok = proc->setBusesLayout (mono);
                    proc->prepareToPlay (48000, 512);
                    double e0 = 0, e1 = 0;
                    for (int b = 0; b < 30; ++b)
                    {
                        buf.clear();
                        proc->processBlock (buf, midi);
                        e0 += buf.getRMSLevel (0, 0, buf.getNumSamples());
                        e1 += buf.getRMSLevel (1, 0, buf.getNumSamples());
                    }
                    check (ok && e0 > 0.0 && ! (e1 > 0.0), "mono output, stereo input: sound on channel 0 only (out " + String (proc->getTotalNumOutputChannels()) + ", in " + String (proc->getTotalNumInputChannels()) + ", rms " + String (e0, 3) + " / " + String (e1, 3) + ")");
                    proc->releaseResources();
                    proc->setBusesLayout (layout);
                    proc->prepareToPlay (48000, 512);
                    // ---- SAMPLING recorder used before prepare(): returns at once (it used to loop for ever)
                    SampleRecorder fresh;
                    float x[64] = {};
                    fresh.process (x, x, 64);
                    check (true, "SampleRecorder::process before prepare returns");
                    // ---- SAMPLING Gain (guide §6): defaults, applied before the meter, ramped when it changes
                    check (near (fresh.gainDb[0].load(), 0.0f) && near (fresh.gainDb[1].load(), 0.0f) && near (fresh.gainDb[2].load(), 0.0f)
                               && near (fresh.gainDb[3].load(), kRecOutputLossDb) && near (fresh.gainDb[4].load(), kRecOutputLossDb),
                           "SAMPLING Gain defaults: inputs 0 dB, GrainBox output sources +" + String (kRecOutputLossDb, 1) + " dB");
                    fresh.prepare (48000, 64);
                    fresh.source = (int) RecSource::Output;
                    fresh.gainDb[(int) RecSource::Output] = 6.0f;
                    std::fill (std::begin (x), std::end (x), 0.1f);
                    float pl = 0, pr = 0;
                    fresh.process (x, x, 64);
                    fresh.takePeaks (pl, pr);
                    check (near (pl, 0.1f * Decibels::decibelsToGain (6.0f)) && near (pr, pl), "Gain +6 dB on the meter (" + String (pl, 4) + ")");
                    fresh.gainDb[(int) RecSource::Output] = -6.0f;
                    fresh.process (x, x, 64);
                    fresh.takePeaks (pl, pr);
                    check (pl < 0.1f * Decibels::decibelsToGain (6.0f) && pl > 0.1f, "a Gain change is ramped over the block (" + String (pl, 4) + ")");
                    fresh.process (x, x, 64);
                    fresh.takePeaks (pl, pr);
                    check (near (pl, 0.1f * Decibels::decibelsToGain (-6.0f)), "then the new Gain, -6 dB (" + String (pl, 4) + ")");
                    fresh.gainDb[(int) RecSource::Input1] = 0.0f;
                    fresh.source = (int) RecSource::Input1;
                    fresh.process (x, x, 64);
                    fresh.takePeaks (pl, pr);
                    check (pl < 1e-6f, "one Gain per source: Input 1 has no input here, silence");
                }
                m.deleteAllSamples();
                render (30, *proc);
                field.tickMarks();
                field.repaint();
                check (m.grainsInUse() == 0, "deleted while sounding: silent, no crash");
                ++step; return;
            }
            case 13:
            {
                // ---- a file whose header claims hours (a FLAC saying 9 h) is refused with a toast, not allocated
                broken = dir.getChildFile ("broken_header.flac");
                {
                    AudioBuffer<float> b (1, 4410);
                    b.clear();
                    std::unique_ptr<OutputStream> os = std::make_unique<FileOutputStream> (broken);
                    auto w = FlacAudioFormat().createWriterFor (os, AudioFormatWriterOptions {}.withSampleRate (44100).withNumChannels (1).withBitsPerSample (16));
                    if (w != nullptr) w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
                }
                MemoryBlock bytes;
                broken.loadFileAsData (bytes);
                auto* d = static_cast<uint8*> (bytes.getData());
                brokenIsFlac = bytes.getSize() > 26 && std::memcmp (d, "fLaC", 4) == 0 && (d[4] & 0x7f) == 0;   // STREAMINFO first
                if (brokenIsFlac)
                {
                    // STREAMINFO total samples: the low 4 bits of byte 21 and bytes 22-25 (big-endian)
                    const uint32 total = 1500000000u;
                    d[21] = (uint8) (d[21] & 0xf0);
                    for (int i = 0; i < 4; ++i) d[22 + i] = (uint8) (total >> (24 - 8 * i));
                    broken.replaceWithData (bytes.getData(), bytes.getSize());
                }
                toasts.last = {};
                m.importAudioFiles ({ broken });
                ++step; return;
            }
            case 14:
                if (! waitFor (! m.isLoading() && toasts.last.contains ("is longer than 30 minutes"), "long file refused")) return;
                check (brokenIsFlac && m.library.empty() && toasts.last.contains ("is longer than 30 minutes"),
                       "a header claiming hours is refused (" + toasts.last + ")");
                check (toasts.lastIsError && editor->getToast().isVisible() && editor->getToast().text == toasts.last, "and the toast is an error");
                ++step; return;
            case 15:
            {
                // ---- background image (guide §3, decision 31): one per space, only seen, linked
                m.newSession();
                m.selectOnly (boxKey (0, 0));
                m.clearSelection();
                png = picture ("score.png", 800, 400, Colour (0xffd01818), Colour (0xff1830d0));
                bad = dir.getChildFile ("bad.png");
                bad.replaceWithText ("not an image");
                m.loadImageFile (0, png);
                check (m.isLoadingImage() && ! m.images[0].has(), "image: read in the background");
                ++step; return;
            }
            case 16:
            {
                if (! waitFor (! m.isLoadingImage(), "image loads")) return;
                auto pixel = [&field] (Point<float> p)
                {
                    const auto img = field.createComponentSnapshot (field.getLocalBounds(), true, 1.0f);
                    return img.getPixelAt (roundToInt (p.x), roundToInt (p.y));
                };
                const auto h0 = field.halfBounds (0), h1 = field.halfBounds (1);
                const Point<float> spot (h0.getX() + h0.getWidth() * 0.1f, h0.getBottom() - 6.0f);   // red part, no box, no guide
                const auto& imA = m.images[0];
                check (imA.valid() && imA.name == "score.png" && imA.path == png.getFullPathName() && imA.data.isEmpty()
                           && near (imA.amount, 0.35f) && ! imA.crop && ! toasts.lastIsError && toasts.last.startsWith ("Background image of space A"),
                       "image: a PNG is space A's, linked, Amount 35 %, Stretch (" + toasts.last + ")");
                const Colour mixed = pixel (spot);
                check (mixed.getRed() > mixed.getBlue() + 40 && mixed.getBlue() > 100, "the field shows it mixed with the colour (" + mixed.toString() + ")");
                check (! m.images[1].has() && pixel ({ h1.getX() + 20.0f, h1.getBottom() - 6.0f }) == Colour (DEFAULT_BACKGROUND[1]), "space B keeps its colour");
                check (insp.imageBtn.getButtonText() == "score.png" && insp.imageAmount.isVisible() && insp.imageX.isVisible(),
                       "SETTINGS: the image's name, Amount and Fit, x");
                snapshot ("editor_image@2x.png", 2.0f);
                m.setImageAmount (0, 0.0f);
                check (pixel (spot) == Colour (DEFAULT_BACKGROUND[0]), "Amount 0: only the colour");
                m.setImageAmount (0, 1.0f);
                const Colour full = pixel (spot);
                check (full.getRed() > 190 && full.getBlue() < 60, "Amount 100 %: the image (" + full.toString() + ")");
                m.setImageCrop (0, true);
                m.guidesVisible = false; m.notifySettings();
                check (m.images[0].crop && pixel (spot).getRed() > 150, "Fit: Crop; G hides the guides, not the image");
                m.guidesVisible = true; m.notifySettings();
                // a session links it
                imageJson = JSON::parse (JSON::toString (m.toSessionJson()));
                const var im = imageJson["spaces"][0]["image"];
                check (im["path"].toString() == png.getFullPathName() && im["name"] == var ("score.png") && im["fit"] == var ("crop")
                           && near ((float) im["amount"], 1.0f) && ! JSON::toString (imageJson).contains ("base64") && ! imageJson["spaces"][1].hasProperty ("image"),
                       "the session links it {path, name, amount, fit}, no image data");
                insp.imageX.onClick();
                check (! m.images[0].has() && ! insp.imageAmount.isVisible() && insp.imageBtn.getButtonText() == "Load Image", "x removes it");
                m.applySessionJson (imageJson, {});
                // a session saved with a copy inside, for space B
                MemoryBlock bytes;
                png.loadFileAsData (bytes);
                auto old = JSON::parse (JSON::toString (imageJson));
                auto* o = new DynamicObject();
                o->setProperty ("name", "old.jpg");
                o->setProperty ("data", "data:image/png;base64," + Base64::toBase64 (bytes.getData(), bytes.getSize()));
                o->setProperty ("amount", 0.6);
                o->setProperty ("fit", "stretch");
                old["spaces"][0].getDynamicObject()->removeProperty ("image");
                old["spaces"][1].getDynamicObject()->setProperty ("image", var (o));
                imgProc = std::make_unique<GrainBoxProcessor>();
                imgProc->prepareToPlay (48000, 512);
                imgProc->model.applySessionJson (old, {});
                imageJson = old;
                ++step; return;
            }
            case 17:
            {
                auto& a = imgProc->model;
                if (! waitFor (! m.isLoadingImage() && ! a.isLoadingImage(), "images of the sessions load")) return;
                check (m.images[0].valid() && m.images[0].crop && near (m.images[0].amount, 1.0f), "loading the session brings it back");
                const var before = imageJson["spaces"][1]["image"], again = a.toSessionJson()["spaces"][1]["image"];
                check (a.images[1].valid() && a.images[1].image.getWidth() == 800 && ! a.images[0].has() && again["data"] == before["data"]
                           && again["name"] == before["name"] && near ((float) again["amount"], 0.6f) && ! again.hasProperty ("path"),
                       "a session with a copy inside still opens, and keeps it when saved again");
                // the same through the plugin state
                MemoryBlock st;
                imgProc->getStateInformation (st);
                imgProc2 = std::make_unique<GrainBoxProcessor>();
                imgProc2->prepareToPlay (48000, 512);
                imgProc2->setStateInformation (st.getData(), (int) st.getSize());
                // a session whose image is not there
                auto gone = JSON::parse (JSON::toString (m.toSessionJson()));
                auto* o = gone["spaces"][0]["image"].getDynamicObject();
                o->setProperty ("path", "/nowhere/gone.png");
                o->setProperty ("name", "gone.png");
                { const ScopedLock sl (m.store.lock); m.store.sessions["with-gone.json"] = { File(), gone }; }
                const String msg = m.selectSession (m.store.displayNames().indexOf ("with-gone"));
                const var kept = m.toSessionJson()["spaces"][0]["image"];
                check (msg.contains ("background image not found: gone.png") && m.store.messageIsError && m.images[0].has() && ! m.images[0].valid(),
                       "an image that is not there: the plain colour, and it is an error (" + msg + ")");
                check (kept["path"] == var ("/nowhere/gone.png") && kept["name"] == var ("gone.png") && insp.imageBtn.getButtonText().contains ("gone.png")
                           && insp.imageX.isVisible(), "its link stays when saved again; SETTINGS shows its name and x");
                m.store.remove (m.store.displayNames().indexOf ("with-gone"));
                m.applySessionJson (m.toSessionJson(), {});
                m.loadImageFile (0, png);
                ++step; return;
            }
            case 18:
            {
                if (! waitFor (! m.isLoadingImage() && ! imgProc2->model.isLoadingImage(), "the image again")) return;
                check (imgProc2->model.images[1].valid() && imgProc2->model.images[1].data == imgProc->model.images[1].data, "a copy inside also comes back from the plugin state");
                check (m.images[0].valid(), "Load Image over a missing one");
                m.loadImageFile (0, bad);
                ++step; return;
            }
            case 19:
            {
                if (! waitFor (! m.isLoadingImage(), "bad image refused")) return;
                check (m.images[0].valid() && m.images[0].name == "score.png" && toasts.last.contains ("Could not read") && toasts.lastIsError
                           && editor->getToast().text == toasts.last, "an unreadable file: an error, the image stays (" + toasts.last + ")");
                // dropped on the right half: B's; the pictures of a dropped folder (covers) are not taken
                const auto fb = editor->getField().getBounds();
                const File folder = dir.getChildFile ("album");
                folder.createDirectory();
                png.copyFileTo (folder.getChildFile ("cover.png"));
                editor->filesDropped ({ folder.getFullPathName() }, fb.getX() + fb.getWidth() * 3 / 4, fb.getCentreY());
                check (! m.isLoadingImage(), "a dropped folder's pictures are not taken");
                editor->filesDropped ({ picture ("big.png", 4400, 60, Colours::black, Colours::black).getFullPathName(), png.getFullPathName() },
                                      fb.getX() + fb.getWidth() * 3 / 4, fb.getCentreY());
                ++step; return;
            }
            case 20:
            {
                if (! waitFor (! m.isLoadingImage() && m.images[1].has(), "dropped image loads")) return;
                check (m.images[1].valid() && m.images[1].name == "big.png" && m.images[0].name == "score.png", "dropped on a half: the first one, for that space");
                check (m.images[1].image.getWidth() <= ixi::BackImage::kMaxSide, "a big one is made smaller in memory (" + String (m.images[1].image.getWidth()) + " px)");
                m.setImageAmount (1, 1.0f);
                const bool dark = m.isSpaceDark (1);
                m.setImageAmount (1, 0.2f);
                check (dark && ! m.isSpaceDark (1), "a dark image makes the ink of its space light");
                MemoryBlock st;
                proc->getStateInformation (st);
                const auto xml = AudioProcessor::getXmlFromBinary (st.getData(), (int) st.getSize());
                const String text = xml != nullptr ? xml->toString() : String();
                check (text.contains ("score.png") && text.contains ("big.png") && ! text.contains ("base64"), "the plugin state links them, no image data");
                imgProc2 = std::make_unique<GrainBoxProcessor>();
                imgProc2->prepareToPlay (48000, 512);
                imgProc2->setStateInformation (st.getData(), (int) st.getSize());
                ++step; return;
            }
            case 21:
            {
                auto& b = imgProc2->model;
                if (! waitFor (! b.isLoadingImage(), "images of the state load")) return;
                check (b.images[0].valid() && b.images[1].valid() && near (b.images[1].amount, 0.2f) && b.images[1].name == "big.png", "state: both images back");
                b.newSession();
                check (! b.images[0].has() && ! b.images[1].has(), "new session removes both images");
                m.resetToDefault();
                check (! m.images[0].has() && ! m.images[1].has(), "reset to default removes both images");
                m.loadImageFile (0, png);
                m.removeImage (0);   // removed while it is read: it does not come back
                // ---- states of earlier versions, as they saved them
                restoreOldState (*imgProc, "state_v010.xml");
                restoreOldState (*imgProc2, "state_next.xml");   // B's image as a copy, kept apart
                ++step; return;
            }
            case 22:
            {
                auto& a = imgProc->model;
                auto& b = imgProc2->model;
                if (! waitFor (! m.isLoadingImage() && ! a.isLoading() && ! b.isLoading() && ! b.isLoadingImage() && a.library.size() == 2 && b.library.size() == 2,
                               "old states load")) return;
                check (! m.images[0].has(), "an image removed while it is read does not come back");
                for (auto* o : { &a, &b })
                {
                    const String v = o == &a ? "v0.1.0" : "before the links";
                    check (o->pitchGrid (1) == ixi::PitchGrid::Scale && o->scaleIndex (1) == 1 && o->pitchGrid (0) == ixi::PitchGrid::Off
                               && o->scaleIndex (0) == ixi::kDefaultScale, "state (" + v + "): the same scales (B: Major)");
                    check (o->spaceSample (0) != nullptr && o->spaceSample (0)->name == "amiu" && o->spaceSample (1) != nullptr && o->spaceSample (1)->name == "hole"
                               && near (o->boxPos (0, 4).x, 0.9f, 1e-3f) && near (o->boxPos (1, 0).x, 0.3f, 1e-3f) && o->activeSpace == 1,
                           "state (" + v + "): sounds and boxes");
                    check (o->store.displayNames().contains ("1 Calm") && o->store.displayNames().contains ("4 Extreme") && o->store.selected == "grainbox-test.json",
                           "state (" + v + "): its session, and the presets");
                }
                check (! a.images[1].has() && b.images[1].valid() && b.images[1].name == "score.png" && b.images[1].image.getWidth() == 800
                           && b.toSessionJson()["spaces"][1]["image"]["data"].toString().startsWith ("data:image/jpeg;base64,"),
                       "state (before the links): B's image, still inside");
                imgProc.reset();
                imgProc2.reset();
                ++step; return;
            }
            case 23:
            {
                // ---- the four presets (guide §5 "Presets")
                imgProc = std::make_unique<GrainBoxProcessor>();
                imgProc->prepareToPlay (48000, 512);
                imgProc->model.addListener (&toasts);
                auto& pm = imgProc->model;
                pm.deleteAllSamples();   // the sound inside the app: here the library is empty
                const std::pair<const char*, int> files[] = { { BinaryData::_1_Calm_json, BinaryData::_1_Calm_jsonSize },
                                                              { BinaryData::_2_Rhythm_json, BinaryData::_2_Rhythm_jsonSize },
                                                              { BinaryData::_3_Melody_json, BinaryData::_3_Melody_jsonSize },
                                                              { BinaryData::_4_Extreme_json, BinaryData::_4_Extreme_jsonSize } };
                check (pm.store.displayNames() == presetNames() && pm.store.selectedIndex() < 0, "a new app: the four presets, none selected");
                const String first = pm.selectSession (0);
                check (first == "Preset \"1 Calm\" loaded. Load a sample to hear it." && ! pm.store.messageIsError, "nothing loaded: silent, and it says so: " + first);
                bool clean = true;
                String notBack;
                for (int k = 0; k < 4; ++k)
                {
                    const String text = String::fromUTF8 (files[k].first, files[k].second);
                    for (auto* word : { "sample", "\"image\"", "path", "/", "\\" }) clean = clean && ! text.containsIgnoreCase (word);
                    pm.selectSession (k);
                    auto strip = [] (var v)
                    {
                        for (auto* key : { "savedAt", "samples", "activeSample" }) v.getDynamicObject()->removeProperty (key);
                        for (auto& sp : *v["spaces"].getArray()) sp.getDynamicObject()->removeProperty ("sample");
                        return JSON::toString (v, true);
                    };
                    const String asFile = strip (JSON::parse (text)), asApp = strip (JSON::parse (JSON::toString (pm.toSessionJson())));
                    if (asFile != asApp)
                    {
                        notBack << presetNames()[k] << " ";
                        if (shots != File())
                        {
                            shots.getChildFile ("preset" + String (k + 1) + "-file.json").replaceWithText (asFile);
                            shots.getChildFile ("preset" + String (k + 1) + "-app.json").replaceWithText (asApp);
                        }
                    }
                }
                check (clean, "the presets carry no samples, paths nor image");
                check (notBack.isEmpty(), "GrainBox writes each back unchanged " + notBack);
                // removed ones stay removed (states from before the presets show them: above)
                pm.store.remove (1);
                MemoryBlock st;
                imgProc->getStateInformation (st);
                auto againPtr = std::make_unique<GrainBoxProcessor>();
                auto& again = *againPtr;
                again.setStateInformation (st.getData(), (int) st.getSize());
                check (again.model.store.displayNames() == StringArray { "1 Calm", "3 Melody", "4 Extreme" }, "a removed preset stays removed");
                pm.store.addPreset ("2 Rhythm.json", files[1].first, files[1].second);   // back, as after importing it
                pm.setActiveSpace (1);
                pm.importAudioFiles ({ hole });
                ++step; return;
            }
            case 24:
            {
                auto& pm = imgProc->model;
                if (! waitFor (pm.library.size() == 1 && ! pm.isLoading(), "a sound for the preset")) return;
                check (pm.spaceSample (0) != nullptr && pm.spaceSample (1) != nullptr, "the first sound loaded after a preset goes to both spaces");
                pm.importAudioFiles ({ amiu, loudSaw() });
                pm.loadImageFile (0, png);
                ++step; return;
            }
            case 25:
            {
                auto& pm = imgProc->model;
                if (! waitFor (pm.library.size() == 3 && ! pm.isLoading() && ! pm.isLoadingImage(), "sounds and image for the presets")) return;
                pm.setImageAmount (0, 0.6f);
                bool sounds = true, image = true, play = true, silent = false, limited = true;
                String peaks;
                float worst = 0;
                for (int k = 0; k < 4; ++k)
                {
                    pm.setSpaceSample (0, pm.library[1]->id);
                    pm.setSpaceSample (1, pm.library[0]->id);
                    pm.setPlaying (k % 2 == 0);
                    const String msg = pm.selectSession (pm.store.displayNames().indexOf (presetNames()[k]));
                    play = play && pm.isPlaying() == (k % 2 == 0) && msg == "Preset \"" + presetNames()[k] + "\" loaded.";
                    sounds = sounds && pm.library.size() == 3 && pm.spaceSampleId[0] == pm.library[1]->id && pm.spaceSampleId[1] == pm.library[0]->id;
                    image = image && pm.images[0].valid() && near (pm.images[0].amount, 0.6f);
                    pm.setPlaying (true);
                    limited = limited && pm.isLimiterOn();
                    pm.setParam ("limiter", 0.0f);   // or this test would always pass
                    peaks << presetNames()[k] << ":";
                    for (int src = 0; src < 2; ++src)   // the test sounds, then a saw at full scale in both spaces
                    {
                        if (src == 1) for (int s = 0; s < NUM_SPACES; ++s) pm.setSpaceSample (s, pm.library[2]->id);
                        std::unique_ptr<AudioFormatWriter> wav;   // to listen to, next to the screenshots
                        if (shots != File() && src == 0)
                        {
                            const File f = shots.getChildFile ("preset " + presetNames()[k] + ".wav");
                            f.deleteFile();
                            std::unique_ptr<OutputStream> os = f.createOutputStream();
                            if (os != nullptr) wav = WavAudioFormat().createWriterFor (os, AudioFormatWriterOptions {}.withSampleRate (48000).withNumChannels (2).withBitsPerSample (24));
                        }
                        float peak = 0;
                        for (int b = 0; b < 48000 * 10 / 512; ++b)
                        {
                            buf.clear();
                            imgProc->processBlock (buf, midi);
                            if (wav != nullptr) wav->writeFromAudioSampleBuffer (buf, 0, buf.getNumSamples());
                            peak = std::max (peak, buf.getMagnitude (0, buf.getNumSamples()));
                        }
                        silent = silent || peak < 0.01f;
                        worst = std::max (worst, peak);
                        peaks << " " << String (Decibels::gainToDecibels (peak), 1);
                    }
                    peaks << " dBFS  ";
                }
                check (sounds, "a preset keeps the library and the sound of each space");
                check (image, "a preset leaves the user's image as it is");
                check (play, "a preset neither starts nor stops the sound; its toast names it");
                check (limited, "a preset opens with the limiter on");
                check (worst < 1.0f && ! silent, "each preset stays under 0 dBFS with the limiter off (test sounds, full-scale saw): " + peaks.trim());
                if (shots != File())
                {
                    std::unique_ptr<GrainBoxEditor> ed (static_cast<GrainBoxEditor*> (imgProc->createEditor()));
                    ed->setSize (1280, 820);
                    pm.removeImage (0);
                    for (int k = 0; k < 4; ++k)
                    {
                        pm.selectSession (pm.store.displayNames().indexOf (presetNames()[k]));
                        for (int b = 0; b < 100; ++b) { buf.clear(); imgProc->processBlock (buf, midi); }
                        const File f = shots.getChildFile ("preset_" + String (k + 1) + ".png");
                        f.deleteFile();
                        FileOutputStream os (f);
                        PNGImageFormat().writeImageToStream (ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f), os);
                    }
                }
                pm.removeListener (&toasts);
                imgProc.reset();
                ++step; return;
            }
            case 26:
            {
                // ---- sliders move pixel by pixel (guide §3): each pixel is another value, kept as it is
                insp.setCardOpen (Model::FoldSampling, true);
                m.setRecSource (RecSource::Input1);
                m.loadImageFile (0, png);
                ++step; return;
            }
            case 27:
            {
                if (! waitFor (! m.isLoadingImage(), "image for its slider")) return;
                auto everyPixel = [] (Slider& sl, std::function<float()> value, const String& name)
                {
                    int same = 0, steps = 0;
                    float last = -1e9f;
                    const float y = (float) sl.getHeight() * 0.5f;
                    const int x0 = sl.getWidth() / 3, x1 = 2 * sl.getWidth() / 3;
                    sl.mouseDown (mouseAt (sl, { (float) x0, y }));
                    for (int x = x0; x <= x1; ++x, ++steps)
                    {
                        sl.mouseDrag (mouseAt (sl, { (float) x, y }).withNewPosition (Point<float> ((float) x, y)));
                        same += value() <= last ? 1 : 0;
                        last = value();
                    }
                    sl.mouseUp (mouseAt (sl, { (float) x1, y }));
                    check (sl.getInterval() <= 0.0 && steps > 40 && same == 0, name + ": every pixel is another value (" + String (steps) + " px, " + String (same) + " repeated)");
                };
                everyPixel (insp.recGain, [&m] { return m.recGainDb (RecSource::Input1); }, "SAMPLING Gain");
                everyPixel (insp.recThreshold, [&m] { return m.recThresholdDb(); }, "SAMPLING Start at");
                everyPixel (insp.imageAmount, [&m] { return m.images[0].amount; }, "Image Amount");
                m.setRecGainDb (RecSource::Input1, 0.0f);
                m.setRecThresholdDb (kRecThresholdOff);
                insp.setCardOpen (Model::FoldSessions, true);
                check ((float) insp.idealHeight() <= 4000, "panel with everything open: " + String (insp.idealHeight()) + " px");
                snapshot ("panel_all_open@2x.png", 2.0f);
                insp.setCardOpen (Model::FoldSampling, false);
                insp.setCardOpen (Model::FoldSessions, false);
                m.resetToDefault();
                // ---- Pelog: the box lands on its notes, between semitones, and the arrows step through them
                m.setActiveSpace (0);
                insp.gridBox.setSelectedId ((int) ixi::PitchGrid::Scale + 1, sendNotificationSync);
                check (insp.scaleBox.getNumItems() == 16 && insp.scaleBox.getItemText (12) == "Pelog", "16 scales in the menu");
                insp.scaleBox.setSelectedItemIndex (12, sendNotificationSync);
                m.setParam (paramId (0, Rate), 1.0f);
                const auto red = field.boxCentre (boxKey (0, 2));
                const auto pxPerRate = (field.halfBounds (0).getHeight() - FieldComponent::BOX_PX) / 4.0f;
                field.mouseDown (mouseAt (field, red));
                field.mouseDrag (mouseAt (field, red.translated (0, -0.15f * pxPerRate)));   // rate 1 -> 1.15 (+2.4 st)
                field.mouseUp (mouseAt (field, red.translated (0, -0.15f * pxPerRate)));
                check (near (m.spaceParam (0, Rate), std::exp2 (2.7f / 12.0f), 1e-4f), "Pelog: the dragged Red lands on +2.7 st: " + String (m.spaceParam (0, Rate), 4));
                m.selectOnly (boxKey (0, 2));
                editor->keyPressed (KeyPress (KeyPress::downKey));
                check (near (m.spaceParam (0, Rate), std::exp2 (1.2f / 12.0f), 1e-4f), "arrow down: +1.2 st, the next line");
                snapshot ("editor_pelog@2x.png", 2.0f);
                m.resetToDefault();
                m.clearSelection();
                step = 40; return;
            }
            case 40:
            {
                // ---- the wheel over a slider or a menu changes nothing (guide §3)
                int wheels = 0;
                String moved;
                std::function<void (Component&)> scroll = [&] (Component& c)
                {
                    auto* sl = dynamic_cast<Slider*> (&c);
                    auto* cb = dynamic_cast<ComboBox*> (&c);
                    if (sl != nullptr || cb != nullptr)
                    {
                        const double v = sl != nullptr ? sl->getValue() : cb->getSelectedItemIndex();
                        MouseWheelDetails w { 0.0f, 1.0f, false, false, false };
                        for (float dy : { 1.0f, -1.0f }) { w.deltaY = dy; c.mouseWheelMove (mouseAt (c, c.getLocalBounds().getCentre().toFloat()), w); if (! exactlyEqual (v, sl != nullptr ? sl->getValue() : (double) cb->getSelectedItemIndex())) moved << c.getTitle() << "?"; }
                        ++wheels;
                    }
                    for (auto* child : c.getChildren()) scroll (*child);
                };
                insp.gridBox.setSelectedItemIndex (1, sendNotificationSync);
                m.setParam ("masterVolume", -10.0f);
                scroll (*editor);
                check (wheels >= 8 && moved.isEmpty(), "the wheel over the " + String (wheels) + " sliders and menus changes nothing " + moved);
                m.newSession();
                m.deleteAllSamples();
                m.importAudioFiles ({ loudSaw() });
                ++step; return;
            }
            case 41:
            {
                if (! waitFor (m.library.size() == 1 && ! m.isLoading(), "the limiter's sample")) return;
                // ---- the limiter at the output (guide §6)
                auto loud = [&]
                {
                    m.setParam ("masterVolume", 6.0f);
                    for (int s = 0; s < NUM_SPACES; ++s)
                    {
                        m.setParam (paramId (s, Amp), 0.9f);
                        m.setParam (paramId (s, Dur), 1.0f);
                        m.setParam (paramId (s, TrigRate), 20.0f);
                    }
                };
                loud();
                m.setPlaying (true);
                auto peakOf = [&] (int blocks = 200) { float pk = 0; for (int k = 0; k < blocks; ++k) { render (1, *proc); pk = std::max (pk, buf.getMagnitude (0, 512)); } return pk; };
                const int late = ixi::Limiter::latency (48000);
                check (m.isLimiterOn() && proc->getLatencySamples() == late, "the limiter is on by default, 3 ms late (" + String (late) + ")");
                insp.setCardOpen (Model::FoldSettings, true);
                insp.limiterToggle().onChange (false);
                check (! m.isLimiterOn(), "its switch in SETTINGS turns it off");
                peakOf (300);
                const float off = peakOf (400);
                check (off > 1.5f && proc->getLatencySamples() == late, "off: the output goes over 0 dBFS (" + String (off, 2) + ")");
                check (! (bool) m.toSessionJson()["limiter"], "the session says off");
                MemoryBlock offState;
                proc->getStateInformation (offState);
                m.setParam ("limiter", 1.0f);
                peakOf();
                float l = 0, r = 0;
                m.takePeaks (l, r);
                File out;
                String err;
                check (proc->startRecording (out, err), "Rec WAV on " + err);
                const float on = peakOf (100);
                proc->stopRecording();
                m.takePeaks (l, r);
                check (on <= 1.0001f && on > 0.5f, "on: the output stays at 0 dBFS (" + String (on, 4) + ")");
                check (std::abs (std::max (l, r) - on) < 1e-6f, "the meters show what comes out");
                {
                    std::unique_ptr<AudioFormatReader> rd (WavAudioFormat().createReaderFor (out.createInputStream().release(), true));
                    AudioBuffer<float> w (2, 100 * 512);
                    const bool read = rd != nullptr && rd->read (&w, 0, w.getNumSamples(), 0, true, true);
                    check (read && std::abs (w.getMagnitude (0, w.getNumSamples()) - on) < 1e-3f, "Rec WAV records after the limiter");
                }
                insp.tick();
                const String said = insp.limiterBadge.isVisible() ? insp.limiterBadge.getText() : String();
                check (said.isNotEmpty() && std::abs (said.getFloatValue() + Decibels::gainToDecibels (off)) < 3.0f,
                       "the panel says how much the limiter takes off: " + said + " (" + String (-Decibels::gainToDecibels (off), 1) + " dB)");
                check (insp.limiterBadge.getRight() < insp.limiterToggle().getX(), "and it does not touch the switch");
                snapshot ("limiter@2x.png", 2.0f);
                m.setPlaying (false);                     // in silence it still recovers, but it turns nothing down (SYNC row 39)
                peakOf (40);
                insp.tick();
                Thread::sleep (1050);
                peakOf (4);
                insp.tick();
                check (m.isLimiterOn() && ! insp.limiterBadge.isVisible(), "stopped after many peaks: the label goes off at once");
                m.setPlaying (true);
                peakOf (100);
                m.setParam ("limiter", 0.0f);
                peakOf (400);                             // it gives the volume back
                insp.tick();
                Thread::sleep (1050);
                peakOf (4);
                insp.tick();
                check (! insp.limiterBadge.isVisible(), "limiter off: nothing next to its name");
                m.setParam ("limiter", 1.0f);
                proc->setStateInformation (offState.getData(), (int) offState.getSize());
                check (! m.isLimiterOn(), "off comes back with the plugin state");
                restoreOldState (*proc, "state_v010.xml");
                check (m.isLimiterOn(), "a state from before the limiter: on");
                m.setParam ("limiter", 0.0f);
                auto oldSession = JSON::parse (JSON::toString (m.toSessionJson()));
                oldSession.getDynamicObject()->removeProperty ("limiter");
                m.applySessionJson (oldSession, {});
                check (m.isLimiterOn(), "a session from before the limiter: on");
                ++step; return;
            }
            case 42:
            {
                if (! waitFor (! m.isLoading(), "the old state's samples")) return;
                // ---- SAMPLING stopped just when the sound starts it: it stays stopped (guide §6)
                {
                    SampleRecorder rec;
                    rec.prepare (48000, 256);
                    rec.source = (int) RecSource::Output;
                    rec.thresholdDb = -20.0f;
                    std::atomic<bool> done { false };
                    std::atomic<int> blocks { 0 };
                    std::thread audio ([&]
                    {
                        std::vector<float> x (256, 0.5f);
                        while (! done) { rec.process (x.data(), x.data(), 256); ++blocks; }
                    });
                    int stuck = 0;
                    Random rnd (1);
                    const File f = dir.getChildFile ("race.wav");
                    for (int i = 0; i < 1500; ++i)
                    {
                        String e;
                        rec.start (f, e);
                        for (int k = rnd.nextInt (400); --k >= 0;) std::atomic_signal_fence (std::memory_order_seq_cst);
                        rec.stop();
                        const int b0 = blocks;
                        while (blocks < b0 + 2) Thread::yield();
                        stuck += rec.getState() != SampleRecorder::State::Idle ? 1 : 0;
                    }
                    done = true;
                    audio.join();
                    check (stuck == 0, "SAMPLING stopped while it starts by itself: stays stopped (" + String (stuck) + " of 1500)");
                }
                // R held: once
                m.setRecSource (RecSource::Output);
                m.recorder.thresholdDb = 0.0f;
                editor->keyStateChanged (false);
                editor->keyPressed (KeyPress ('r', {}, 'r'));
                editor->keyPressed (KeyPress ('r', {}, 'r'));
                check (m.isRecorderActive(), "R held down starts sampling once");
                editor->keyStateChanged (false);
                editor->keyPressed (KeyPress ('r', {}, 'r'));
                check (! m.isRecorderActive(), "R again stops it");
                editor->keyStateChanged (false);
                m.recorder.thresholdDb = kRecThresholdOff;

                // ---- a host asks for the state while another one is being applied: it gets the new one (guide §6)
                {
                    struct Asker : AudioProcessorValueTreeState::Listener
                    {
                        GrainBoxProcessor& p;
                        MemoryBlock got;
                        bool asked = false;
                        explicit Asker (GrainBoxProcessor& x) : p (x) {}
                        void parameterChanged (const String&, float) override
                        {
                            if (std::exchange (asked, true)) return;
                            std::thread host ([this] { p.getStateInformation (got); });
                            host.join();
                        }
                    };
                    m.setParam ("masterVolume", -20.0f);
                    MemoryBlock next;
                    proc->getStateInformation (next);
                    m.setParam ("masterVolume", -3.0f);
                    Asker asker (*proc);
                    proc->apvts.addParameterListener ("masterVolume", &asker);
                    proc->setStateInformation (next.getData(), (int) next.getSize());
                    proc->apvts.removeParameterListener ("masterVolume", &asker);
                    check (asker.asked && asker.got == next, "the state asked for while another is applied is the new one");
                    MemoryBlock after;
                    proc->getStateInformation (after);
                    m.setParam ("masterVolume", 0.0f);
                    MemoryBlock later;
                    proc->getStateInformation (later);
                    check (later != after, "and afterwards it is not kept: a change is in the next one");
                }

                // ---- the sample rate changes while recording: both files end there
                String err;
                check (proc->startRecording (rateFile, err), "Rec WAV on " + err);
                m.startRecorder();
                render (20, *proc);
                libraryBefore = (int) m.library.size();
                proc->prepareToPlay (48000, 512);     // prepared again at the same rate: they go on
                render (20, *proc);
                check (proc->isRecording() && ! m.recorder.rateChanged(), "prepared again at the same rate: the recordings go on");
                proc->prepareToPlay (44100, 512);
                render (20, *proc);                   // before anybody is told
                toasts.last = {}; toasts.lastIsError = false;
                ++step; return;
            }
            case 43:
            {
                if (! waitFor (! proc->isRecording() && (int) m.library.size() == libraryBefore + 1 && ! m.isLoading(), "the rate changed: the recordings end")) return;
                check (! m.isRecorderActive(), "the sample rate changed: SAMPLING and Rec WAV end");
                check (toasts.lastIsError && toasts.last.contains ("sample rate changed"), "and it is told in red (" + toasts.last + ")");
                std::unique_ptr<AudioFormatReader> rd (WavAudioFormat().createReaderFor (rateFile.createInputStream().release(), true));
                check (rd != nullptr && (int) rd->sampleRate == 48000 && rd->lengthInSamples == 40 * 512, "Rec WAV: only what was played at its rate");
                rd.reset (WavAudioFormat().createReaderFor (File (m.library.back()->path).createInputStream().release(), true));
                check (rd != nullptr && (int) rd->sampleRate == 48000 && rd->lengthInSamples == 40 * 512, "SAMPLING: the same");
                // waiting for the threshold: nothing to save, and it ends too
                m.recorder.thresholdDb = 0.0f;
                m.setParam ("masterVolume", -40.0f);
                m.startRecorder();
                render (4, *proc);
                toasts.last = {}; toasts.lastIsError = false;
                proc->prepareToPlay (48000, 512);
                ++step; return;
            }
            case 44:
            {
                if (! waitFor (! m.isRecorderActive(), "the rate changed while waiting")) return;
                check (toasts.lastIsError && toasts.last.contains ("sample rate changed"), "also while waiting for Start at");
                m.recorder.thresholdDb = kRecThresholdOff;
                m.newSession();
                m.deleteAllSamples();
                m.importAudioFiles ({ amiu });
                ++step; return;
            }
            case 45:
            {
                if (! waitFor (m.library.size() == 1 && ! m.isLoading(), "the sound of the NaN tests")) return;
                // ---- three things that made NaN in another app's engine: 0 Hz, a parameter that is NaN, a sample with huge values (guide §10)
                auto finite = [&] { for (int k = 0; k < 40; ++k) { render (1, *proc); for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) if (! std::isfinite (buf.getSample (c, i))) return false; } return true; };
                m.setPlaying (true);
                proc->prepareToPlay (0, 512);
                check (finite(), "0 Hz: the output is finite");
                proc->prepareToPlay (48000, 512);
                String wrong;
                int tried = 0;
                for (auto* p : proc->getParameters())
                {
                    const float was = p->getValue();
                    p->setValueNotifyingHost (std::numeric_limits<float>::quiet_NaN());
                    const bool ok = finite();
                    p->setValueNotifyingHost (was);
                    if (! ok || ! finite() || render (60, *proc) < 1.0e-3f) wrong << p->getName (64) << ", ";
                    ++tried;
                }
                check (wrong.isEmpty(), "each of the " + String (tried) + " parameters as NaN: the output is finite, and it sounds after it " + wrong);
                {
                    const File f = dir.getChildFile ("huge.wav");
                    std::unique_ptr<OutputStream> os = std::make_unique<FileOutputStream> (f);
                    auto w = WavAudioFormat().createWriterFor (os, AudioFormatWriterOptions {}.withSampleRate (48000).withNumChannels (1).withBitsPerSample (32)
                                                                       .withSampleFormat (AudioFormatWriterOptions::SampleFormat::floatingPoint));
                    AudioBuffer<float> b (1, 24000);
                    for (int i = 0; i < 24000; ++i) b.setSample (0, i, (i / 50) % 2 == 0 ? 1.0e30f : -1.0e30f);
                    w->writeFromAudioSampleBuffer (b, 0, 24000);
                    w.reset();
                    m.importAudioFiles ({ f });
                }
                ++step; return;
            }
            case 46:
            {
                if (! waitFor (m.library.size() == 2 && ! m.isLoading(), "the loads of the NaN tests")) return;
                bool ok = true;
                float peak = 0;
                auto play = [&] (int blocks) { peak = 0; for (int k = 0; k < blocks; ++k) { render (1, *proc); for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) ok = ok && std::isfinite (buf.getSample (c, i)); peak = std::max (peak, buf.getMagnitude (0, 512)); } };
                for (int s = 0; s < NUM_SPACES; ++s) m.setSpaceSample (s, m.library.back()->id);
                play (200);
                check (ok && peak > 0.05f && peak <= 1.0001f, "a sample with values of 1e30: the output is finite and under 0 dBFS (peak " + String (peak) + ")");
                for (int s = 0; s < NUM_SPACES; ++s) m.setSpaceSample (s, m.library.front()->id);
                play (4000);                          // the grains and the reverb of the huge one end
                play (2000);
                check (ok && peak > 0.02f && peak <= 1.0001f, "and then a normal one sounds again (peak " + String (peak) + ")");
                m.setPlaying (false);
                m.newSession();
                cardsThatMove (insp);
                step = 47; return;
            }
            case 47:
            {
                // ---- a session in one file with its sounds (guide §5)
                const auto here = dir.getChildFile ("here");
                here.createDirectory();
                hole.copyFileTo (here.getChildFile ("rec-001.aif"));
                png.copyFileTo (here.getChildFile ("score.png"));
                m.deleteAllSamples();
                m.applySessionJson (JSON::parse (R"({ "app": "GrainBox", "samples": [{ "path": "builtin:amiu", "name": "amiu" }], "spaces": [{ "sample": 0 }, {}] })"), {});
                m.importAudioFiles ({ here.getChildFile ("rec-001.aif") }, 1);
                m.loadImageFile (1, here.getChildFile ("score.png"));
                ++step; return;
            }
            case 48:
            {
                if (! waitFor (! m.isLoading() && ! m.isLoadingImage() && m.library.size() == 2, "the sounds and the image of the session")) return;
                m.setSpaceSample (0, m.library[0]->id);
                m.setParam (paramId (1, Rate), 0.5f);
                m.store.saveWithSounds (dir.getChildFile ("live 1.2"), [this] (const String& t) { told.add (t); toldBad = proc->model.store.messageIsError; });
                ++step; return;
            }
            case 49:
            {
                if (! waitFor (told.size() == 2, "save with sounds ends")) return;
                const auto here = dir.getChildFile ("here"), package = dir.getChildFile ("live 1.2.ixisession");
                check (! toldBad && package.existsAsFile(), "save with sounds: one file, its name whole (" + told.joinIntoString (" | ") + ")");
                check (m.library[0]->path.startsWith ("builtin:") && m.library[1]->path == here.getChildFile ("rec-001.aif").getFullPathName(), "the session in use keeps its own files");
                // another computer: those files are not there, but it has another rec-001 in its library
                here.deleteRecursively();
                imgProc = std::make_unique<GrainBoxProcessor>();
                imgProc->prepareToPlay (48000, 512);
                auto& o = imgProc->model;
                o.store.unpackedFolder = dir.getChildFile ("sessions");
                const auto theirs = dir.getChildFile ("theirs");
                theirs.createDirectory();
                amiu.copyFileTo (theirs.getChildFile ("rec-001.flac"));
                amiu.copyFileTo (theirs.getChildFile ("rec-001.aif"));
                o.importAudioFiles ({ theirs.getChildFile ("rec-001.aif") });
                ++step; return;
            }
            case 50:
            {
                auto& o = imgProc->model;
                if (! waitFor (! o.isLoading() && o.library.size() == 2, "the other computer's own sound")) return;
                int index = -1;
                const auto msg = o.store.importFiles ({ dir.getChildFile ("live 1.2.ixisession") }, index);
                check (index >= 0 && ! o.store.messageIsError, "the .ixisession is imported (" + msg + ")");
                o.selectSession (index);
                check (! o.store.messageIsError, "and nothing is missing");
                ++step; return;
            }
            case 51:
            case 53:
            {
                auto& o = imgProc->model;
                if (! waitFor (! o.isLoading() && ! o.isLoadingImage() && o.spaceSample (1) != nullptr && o.images[1].valid(), "the sounds of the .ixisession load")) return;
                const auto* b = o.spaceSample (1);
                const auto* mine = m.spaceSample (1);
                float worst = 1;
                if (b->data->len == mine->data->len)
                {
                    worst = 0;
                    for (int i = 0; i < b->data->len; ++i) worst = std::max (worst, std::abs (b->data->mono[(size_t) i] - mine->data->mono[(size_t) i]));
                }
                check (File (b->path).isAChildOf (dir.getChildFile ("sessions")) && worst < 1.0e-6f, "B has its own sound, not the rec-001 that was there (worst " + String (worst, 8) + ")");
                check (Model::isBuiltIn (o.spaceSample (0)->path) && near (o.spaceParam (1, Rate), 0.5f, 1e-3f), "the sound inside the app, and the boxes");
                check (o.images[1].name == "score.png", "the background image, with its name");
                if (step == 53) { step = 54; return; }
                // its files deleted: picking it again writes them again
                dir.getChildFile ("sessions").deleteRecursively();
                o.deleteAllSamples();
                o.newSession();
                ++step; return;
            }
            case 52:
            {
                auto& o = imgProc->model;
                if (! waitFor (o.library.empty(), "the library is empty")) return;
                o.selectSession (packageIndex (o));
                ++step; return;
            }
            case 54:
            {
                // ---- a sound that is not there is told, and the rest goes in
                told.clear();
                check (m.spaceSample (1) != nullptr && ! File (m.spaceSample (1)->path).existsAsFile(), "B's file is gone from this computer");
                m.store.saveWithSounds (dir.getChildFile ("incomplete.ixisession"), [this] (const String& t) { told.add (t); toldBad = proc->model.store.messageIsError; });
                ++step; return;
            }
            case 55:
            {
                if (! waitFor (told.size() == 2, "save with a sound missing ends")) return;
                check (toldBad && told[1].contains ("rec-001.aif") && dir.getChildFile ("incomplete.ixisession").existsAsFile(), "a missing sound is told in red (" + told[1] + ")");
                // ---- the window: the button, and the file dropped on it
                const auto f = dir.getChildFile ("live 1.2.ixisession");
                bool button = false;
                for (auto* c : insp.sessionRow.getChildren()) if (auto* bt = dynamic_cast<Button*> (c)) button = button || (bt->getButtonText() == "save with sounds" && bt->isVisible());
                check (button && editor->isInterestedInFileDrag ({ f.getFullPathName() }), "the button is in SESSIONS, and the file can be dropped");
                m.store.unpackedFolder = dir.getChildFile ("sessions");
                editor->filesDropped ({ f.getFullPathName() }, 100, 300);
                ++step; return;
            }
            case 56:
            {
                if (! waitFor (! m.isLoading() && m.spaceSample (1) != nullptr && File (m.spaceSample (1)->path).existsAsFile(), "the dropped .ixisession loads")) return;
                check (m.store.displayNames()[m.store.selectedIndex()].startsWith ("live 1.2"), "dropped: it is in the menu and selected");
                // ---- names with a dot are two files, and a folder that cannot be written is said
                for (const char* n : { "take 1.2", "take 1.3" }) m.store.saveTo (dir.getChildFile (n));
                check (dir.getChildFile ("take 1.2.json").existsAsFile() && dir.getChildFile ("take 1.3.json").existsAsFile(), "two sessions whose names have a dot are two files");
                const auto msg = m.store.saveTo (dir.getChildFile ("not there").getChildFile ("x"));
                check (m.store.messageIsError && msg.startsWith ("Could not write"), "a session that cannot be written is told (" + msg + ")");
                imgProc.reset();
                m.newSession();
                step = 28; return;
            }
            case 28:
            {
                // ---- a click on the panel gives the keyboard to no menu (guide §10)
                auto& panel = editor->getInspector();
                check (! panel.getMouseClickGrabsKeyboardFocus() && ! insp.getMouseClickGrabsKeyboardFocus()
                           && ! insp.getParentComponent()->getParentComponent()->getMouseClickGrabsKeyboardFocus(),
                       "panel, viewport and content: a click does not give the keyboard away");
               #if JUCE_LINUX   // real clicks need a window with the focus: sure under Xvfb only
                editor->setVisible (true);
                editor->addToDesktop (ComponentPeer::windowHasTitleBar);
                editor->toFront (true);
                ++step; return;
               #else
                finish();
                return;
               #endif
            }
            case 29:
            {
                auto* peer = editor->getPeer();
                if (! waitFor (peer != nullptr && peer->isFocused() && editor->hasKeyboardFocus (false), "the editor's window has the keyboard")) return;
                auto click = [&] (Component& on, Point<int> p)
                {
                    const auto at = editor->getLocalPoint (&on, p).toFloat();
                    for (int down : { 0, 1, 0 })
                        peer->handleMouseEvent (MouseInputSource::mouse, at, ModifierKeys (down != 0 ? ModifierKeys::leftButtonModifier : 0),
                                                MouseInputSource::defaultPressure, MouseInputSource::defaultOrientation, Time::currentTimeMillis());
                };
                m.selectOnly (boxKey (0, 0));
                auto arrowsMove = [&]
                {
                    const float x = m.boxPos (0, 0).x;
                    peer->handleKeyPress (KeyPress (KeyPress::rightKey));
                    return m.boxPos (0, 0).x > x && editor->hasKeyboardFocus (false);
                };
                Point<int> empty (-1, -1);
                for (int y = 2; y < insp.getHeight() && empty.x < 0; y += 2)
                    for (int x = 2; x < insp.getWidth() && empty.x < 0; x += 2)
                    {
                        bool onFold = false;
                        for (int k = 0; k < Model::NumFoldCards; ++k) onFold = onFold || insp.foldLine (k).contains (x, y);
                        if (insp.getComponentAt (x, y) == &insp && ! onFold) empty = { x, y };
                    }
                check (empty.x >= 0, "panel: an empty part to click");
                click (insp, empty);
                check (arrowsMove(), "after a click on an empty part of the panel the arrows still move the box");
                click (insp, insp.foldLine (Model::FoldSessions).getCentre());
                check (insp.isCardOpen (Model::FoldSessions) && arrowsMove(), "the same after folding a card");
                click (insp.onToggle(), insp.onToggle().getLocalBounds().getCentre().withX (4));
                check (arrowsMove(), "the same after a click on a toggle");
                insp.gridBox.grabKeyboardFocus();
                click (insp, empty);
                check (insp.gridBox.hasKeyboardFocus (true), "a menu in use keeps the keyboard");
                click (editor->getField(), { 5, editor->getField().getHeight() - 5 });
                check (editor->hasKeyboardFocus (false), "a click on the field takes it back");
                m.selectOnly (boxKey (0, 0));   // that click cleared the selection
                m.setPlaying (true);
                peer->handleKeyPress (KeyPress (KeyPress::escapeKey));
                check (m.isPlaying() && m.selected.empty(), "Esc clears the selection, the sound goes on");
                m.selectOnly (boxKey (0, 0));
                check (arrowsMove(), "and the arrows still move a box");
                peer->handleKeyPress (KeyPress (KeyPress::spaceKey, {}, ' '));
                check (! m.isPlaying(), "and Space stops");
                editor->keyStateChanged (false);
                insp.gridBox.grabKeyboardFocus();
                peer->handleKeyPress (KeyPress (KeyPress::escapeKey));
                m.selectOnly (boxKey (0, 0));
                check (arrowsMove(), "Esc in a menu gives the keyboard back to the field");
                insp.setCardOpen (Model::FoldSampling, true);
                m.setRecSource (RecSource::Output);
                insp.recSourceBoxForTests().grabKeyboardFocus();
                check (insp.recSourceBoxForTests().hasKeyboardFocus (true), "the Source menu has the keyboard");
                editor->keyStateChanged (false);
                peer->handleKeyPress (KeyPress ('r', {}, 'r'));
                check (m.isRecorderActive() && editor->hasKeyboardFocus (false), "R after choosing Source: it samples, and the field has the keyboard");
                editor->keyStateChanged (false);
                peer->handleKeyPress (KeyPress ('r', {}, 'r'));
                check (! m.isRecorderActive(), "and R stops it");
                editor->removeFromDesktop();
                finish();
                return;
            }
            default: return;
        }
    }
};

class TestApp : public JUCEApplication
{
public:
    const String getApplicationName() override { return "grainbox_plugin_tests"; }
    const String getApplicationVersion() override { return "1"; }
    void initialise (const String& cmd) override
    {
        runner.shots = cmd.trim().isNotEmpty() ? File (cmd.trim().unquoted()) : File();
        if (runner.shots != File()) runner.shots.createDirectory();
        runner.onDone = [this]
        {
            std::cout << (failures == 0 ? String ("ALL OK") : String (failures) + " FAILURES").toStdString() << std::endl;
            setApplicationReturnValue (failures == 0 ? 0 : 1);
            quit();
        };
        std::cout << "GrainBox plugin tests" << std::endl;
        runner.start();
    }
    void shutdown() override {}
private:
    Runner runner;
};

START_JUCE_APPLICATION (TestApp)
