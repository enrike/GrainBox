// GrainBox — plugin integration tests (processor + model + editor) without an audio device.
// A JUCE app with a real message loop: the steps advance on a Timer (as SpinDrum's / StockSynth's).
// Usage: grainbox_plugin_tests [screenshot_folder]
// SPDX-License-Identifier: GPL-3.0-or-later
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"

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
    struct ToastCatcher : Model::Listener { String last; void toast (const String& t) override { last = t; } } toasts;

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
        proc->model.addListener (&toasts);
        editor.reset (static_cast<GrainBoxEditor*> (proc->createEditor()));
        editor->setSize (1280, 820);
        proc->model.importAudioFiles ({ hole, amiu });
        startTimer (20);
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
        proc2.reset();
        proc.reset();
        dir.deleteRecursively();
        stopTimer();
        if (onDone) onDone();
    }

    static bool near (float a, float b, float tol = 1e-4f) { return std::abs (a - b) <= tol; }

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
                check (proc->getParameters().size() == 2 * (kNumParams + 5) + 2, "parameters: 2 x (17 + region + On + grid + scale) + play + volume ("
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
                    check (! editor->getHelp().isVisible() && editor->isFullScreen(), "Esc closes the help first");
                    editor->keyPressed (KeyPress (KeyPress::escapeKey));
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
                    editor->setSize (900, 600);
                    check (! bar.fullScreenButtonShown(), "the Full Screen button hides when the bar has no room");
                    editor->setSize (1280, 820);
                }
                // ---- background image (guide §3, decision 31): one per space, only seen
                {
                    auto picture = [this] (const String& name, int w, int h, bool noise)
                    {
                        Image img (Image::RGB, w, h, true);
                        Random rnd (7);
                        for (int y = 0; y < h; ++y)
                            for (int x = 0; x < w; ++x)
                                img.setPixelAt (x, y, noise ? Colour ((uint8) rnd.nextInt (256), (uint8) rnd.nextInt (256), (uint8) rnd.nextInt (256))
                                                            : (x < w / 2 ? Colour (0xffd01818) : Colour (0xff1830d0)));
                        auto f = dir.getChildFile (name);
                        f.deleteFile();
                        FileOutputStream os (f);
                        PNGImageFormat().writeImageToStream (img, os);
                        return f;
                    };
                    const File png = picture ("score.png", 800, 400, false);
                    auto pixel = [&field] (Point<float> p)
                    {
                        const auto img = field.createComponentSnapshot (field.getLocalBounds(), true, 1.0f);
                        return img.getPixelAt (roundToInt (p.x), roundToInt (p.y));
                    };
                    const auto h0 = field.halfBounds (0);
                    const Point<float> spot (h0.getX() + h0.getWidth() * 0.1f, h0.getBottom() - 6.0f);   // red part, no box, no guide
                    const Colour before = pixel (spot);
                    check (m.loadImageFile (0, png), "a PNG loads as space A's image");
                    const auto& imA = m.images[0];
                    check (imA.has() && imA.name == "score.png" && near (imA.amount, 0.35f) && ! imA.crop && imA.data.startsWith ("data:image/jpeg;base64,"),
                           "Amount 35 %, Stretch, a JPEG copy (opaque)");
                    const Colour mixed = pixel (spot);
                    check (mixed != before && mixed.getRed() > mixed.getBlue() + 40,
                           "the field shows it mixed with the colour (" + before.toString() + " -> " + mixed.toString() + ")");
                    check (! m.images[1].has() && pixel ({ field.halfBounds (1).getX() + 20.0f, field.halfBounds (1).getBottom() - 6.0f })
                                                    == Colour (DEFAULT_BACKGROUND[1]), "space B keeps its colour");
                    check (insp.imageBtn.getButtonText() == "score.png" && insp.imageAmount.isVisible() && insp.imageX.isVisible(),
                           "SETTINGS: the image's name, Amount and Fit, x");
                    snapshot ("editor_image@2x.png", 2.0f);
                    m.setImageAmount (0, 0.0f);
                    check (pixel (spot) == before, "Amount 0: only the colour");
                    m.setImageAmount (0, 1.0f);
                    const Colour full = pixel (spot);
                    check (full.getRed() > 190 && full.getBlue() < 60, "Amount 100 %: the image (" + full.toString() + ")");
                    m.setImageCrop (0, true);
                    check (m.images[0].crop, "Fit: Crop");
                    m.guidesVisible = false; m.notifySettings();
                    check (pixel (spot).getRed() > 150, "G hides the guides, not the image");
                    m.guidesVisible = true; m.notifySettings();
                    // a session carries a copy
                    const var json = m.toSessionJson();
                    check (json["spaces"][0]["image"]["data"].toString() == m.images[0].data && json["spaces"][0]["image"]["fit"] == var ("crop"),
                           "the session carries the image (data, amount, fit)");
                    m.removeImage (0);
                    check (! m.images[0].has() && ! insp.imageAmount.isVisible() && insp.imageBtn.getButtonText() == "Load Image", "x removes it");
                    m.applySessionJson (json, {});
                    check (m.images[0].has() && m.images[0].crop && near (m.images[0].amount, 1.0f), "loading the session brings it back");
                    // unreadable: a toast, the image stays
                    const File bad = dir.getChildFile ("bad.png");
                    bad.replaceWithText ("not an image");
                    check (! m.loadImageFile (0, bad) && m.images[0].has() && toasts.last.contains ("Cannot read"), "an unreadable file: toast, the image stays");
                    // dropped on the right half: B's
                    editor->openFiles ({ png }, 1);
                    check (m.images[1].has(), "an image dropped on a half is that space's");
                    // a big noisy photo is made smaller until it fits
                    const File big = picture ("photo.png", 2400, 1800, true);
                    const bool bigOk = m.loadImageFile (1, big);
                    check (bigOk && m.images[1].data.length() <= 600000
                               && std::max (m.images[1].image.getWidth(), m.images[1].image.getHeight()) <= 1600,
                           "a big photo: at most 1600 px and 600 000 characters (" + String (m.images[1].image.getWidth()) + " px, "
                               + String (m.images[1].data.length()) + ")");
                    m.resetToDefault();
                    check (! m.images[0].has() && ! m.images[1].has(), "reset to default removes them");
                }
                editor->keyPressed (KeyPress ('h', {}, 'h'));
                check (editor->getHelp().isVisible(), "H opens the help");
                snapshot ("help.png");
                editor->keyPressed (KeyPress (KeyPress::escapeKey));
                check (! editor->getHelp().isVisible() && m.isPlaying(), "Esc closes it (and only that)");
                editor->keyPressed (KeyPress (KeyPress::escapeKey));
                check (! m.isPlaying(), "Esc again: stop");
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
                // right click on a half: that space off / on
                const auto eb = emptyPoint (field, 1);
                field.mouseDown (mouseAt (field, eb, ModifierKeys::rightButtonModifier));
                check (! m.isSpaceOn (1), "right click on B: B off");
                render (10, *proc);
                check (m.engineGrains (1) == 0, "B off: its grains are gone");
                snapshot ("editor_b_off.png");
                field.mouseDown (mouseAt (field, eb, ModifierKeys::rightButtonModifier));
                check (m.isSpaceOn (1), "right click again: B on");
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
                m.loadImageFile (1, dir.getChildFile ("score.png"));
                editor->getInspector().content.setCardOpen (Model::FoldSampling, true);
                editor->getInspector().content.setCardOpen (Model::FoldSettings, false);
                m.setRecGainDb (RecSource::InputPlusOutput, 9.0f);
                proc->getStateInformation (state);
                proc2 = std::make_unique<GrainBoxProcessor>();
                proc2->prepareToPlay (44100, 256);
                {
                    // the image is in the state once, by id, not inside the session strings
                    const auto vt = m.toValueTree();
                    check (vt["images"].toString().contains (m.images[1].id) && ! vt["session"].toString().contains ("base64")
                               && ! vt["sessions"].toString().contains ("base64"), "state: each image once, by id");
                }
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
                check (m2.images[1].has() && m2.images[1].id == m.images[1].id && ! m2.images[0].has(), "state: B's background image");
                m.removeImage (1);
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
                if (! waitFor (! m.isLoading() && toasts.last.contains ("Too long"), "long file refused")) return;
                check (brokenIsFlac && m.library.empty() && toasts.last.contains ("Too long"),
                       "a header claiming hours is refused (" + toasts.last + ")");
                ++step; return;
            case 15:
                render (4, *proc);
                if (! waitFor (true, "")) return;
                finish();
                return;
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
