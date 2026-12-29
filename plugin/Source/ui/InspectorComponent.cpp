// GrainBox — right panel. SPDX-License-Identifier: GPL-3.0-or-later
#include "InspectorComponent.h"

namespace grainbox
{
using namespace juce;
using namespace ixi::ui;

// ---------------------------------------------------------------- ChoiceToggle
void ChoiceToggle::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (slate100); g.fillRoundedRectangle (r, 3.0f);
    g.setColour (slate200); g.drawRoundedRectangle (r, 3.0f, 1.0f);
    g.setFont (mono (10.0f));
    for (int i = 0; i < labels.size(); ++i)
    {
        const auto seg = segment (i).toFloat();
        if (i == selected) { g.setColour (col); g.fillRoundedRectangle (seg, 2.0f); }
        g.setColour (i == selected ? Colours::white : muted);
        g.drawText (labels[i], seg, Justification::centred, false);
    }
}

void ChoiceToggle::mouseDown (const MouseEvent& e)
{
    for (int i = 0; i < labels.size(); ++i)
        if (segment (i).contains (e.getPosition()) && i != selected)
        {
            selected = i;
            repaint();
            if (onChange) onChange (i);
        }
}

Rectangle<int> ChoiceToggle::segment (int i) const
{
    auto r = getLocalBounds().reduced (2);
    const int n = std::max (1, labels.size());
    const int x0 = r.getX() + r.getWidth() * i / n, x1 = r.getX() + r.getWidth() * (i + 1) / n;
    return r.withX (x0).withWidth (x1 - x0);
}

// ---------------------------------------------------------------- RecMeter (from Lauki)
static constexpr float RM_MIN = -60, RM_MAX = 6, RM_FLOOR = -90, RM_FALL = 22;

float RecMeter::xOf (float db) const
{
    return 1.0f + (jlimit (RM_MIN, RM_MAX, db) - RM_MIN) / (RM_MAX - RM_MIN) * ((float) getWidth() - 2.0f);
}

void RecMeter::update (float pl, float pr, bool st, float thr, double dt)
{
    const double now = Time::getMillisecondCounterHiRes();
    const float lv[2] = { pl > 0 ? 20.0f * std::log10 (pl) : RM_FLOOR, pr > 0 ? 20.0f * std::log10 (pr) : RM_FLOOR };
    for (int i = 0; i < 2; ++i)
    {
        auto& c = chans[i];
        const float v = std::max (RM_FLOOR, lv[i]);
        c.disp = v > c.disp ? v : std::max (RM_FLOOR, c.disp - RM_FALL * (float) dt);
        if (v >= c.hold) { c.hold = v; c.holdUntil = now + 1500; }
        else if (now > c.holdUntil) c.hold = std::max (c.disp, c.hold - RM_FALL * (float) dt);
    }
    stereo = st; threshold = thr;
    String key;
    key << (int) st << roundToInt (xOf (thr)) << "|";
    for (auto& c : chans) key << roundToInt (xOf (c.disp)) << ":" << roundToInt (xOf (c.hold)) << "|";
    if (key != lastKey) { lastKey = key; repaint(); }
}

void RecMeter::paint (Graphics& g)
{
    const float w = (float) getWidth(), h = (float) getHeight();
    g.setColour (Colour (0xff171b22));
    g.fillRoundedRectangle (0, 0, w, h, 2.0f);
    ColourGradient grad (Colour (0xff15803d), xOf (RM_MIN), 0, Colour (0xffb91c1c), xOf (RM_MAX), 0, false);
    const std::pair<float, uint32> stops[] = { { -18.f, 0xff22c55e }, { -9.f, 0xffa3e635 }, { -6.f, 0xfffacc15 }, { -3.f, 0xfffb923c }, { 0.f, 0xffef4444 } };
    for (auto& [db, col] : stops) grad.addColour ((xOf (db) - xOf (RM_MIN)) / (xOf (RM_MAX) - xOf (RM_MIN)), Colour (col));
    const int rows = stereo ? 2 : 1;
    const float gap = 2, bh = (h - 2 - gap * (float) (rows - 1)) / (float) rows;
    for (int i = 0; i < rows; ++i)
    {
        const auto& c = chans[i];
        const float y = 1 + (float) i * (bh + gap);
        if (c.disp > RM_MIN) { g.setGradientFill (grad); g.fillRect (1.0f, y, xOf (c.disp) - 1.0f, bh); }
        if (c.hold > RM_MIN)
        {
            g.setColour (c.hold > 0 ? Colour (0xffef4444) : Colours::white.withAlpha (0.8f));
            g.fillRect (xOf (c.hold) - 1.0f, y, 2.0f, bh);
        }
    }
    g.setColour (Colours::white.withAlpha (0.25f));
    g.fillRect (xOf (0), 1.0f, 1.0f, h - 2);
    if (threshold > kRecThresholdOff + 0.5f)
    {
        g.setColour (Colour (0xfffbbf24));
        g.fillRect (xOf (threshold) - 1.0f, 0.0f, 2.0f, h);
    }
}

// ---------------------------------------------------------------- InspectorContent
InspectorContent::InspectorContent (Model& m, AudioProcessorValueTreeState& a) : model (m), apvts (a)
{
    auto add = [this] (std::initializer_list<Component*> cs) { for (auto* c : cs) addAndMakeVisible (c); };
    auto initRow = [&] (ToggleRow& r, const String& name, const String& tip)
    {
        r.name.setText (name);
        r.name.setTooltip (tip);
        add ({ &r.name, &r.seg });
    };

    // ---------------- SPACE
    add ({ &spaceHead, &spaceBadge });
    spaceLbl.setText ("Space");
    spaceSeg.setTooltip ("The active space: A (left half) or B (right half). The card and the keys 1...0 act on it (Tab)");
    spaceSeg.onChange = [this] (int i) { if (! updating) model.setActiveSpace (i); };
    add ({ &spaceLbl, &spaceSeg });
    initRow (onRow, "On", "An off space plays no grains (its sound fades out). Also in the right-click menu of its half; or double-click its background");
    onRow.seg.onChange = [this] (bool on)
    {
        if (updating) return;
        model.setSpaceOn (model.activeSpace, on);
        model.notifyToast ("Space " + String (kSpaceNames[model.activeSpace]) + (on ? " on." : " off."));
    };

    sampleLbl.setText ("Sample");
    sampleBox.setTextWhenNoChoicesAvailable (u8 (IXI_EMDASH " Choose or import audio " IXI_EMDASH));
    sampleBox.setTextWhenNothingSelected (u8 (IXI_EMDASH " Choose or import audio " IXI_EMDASH));
    sampleBox.setTooltip ("The sound of the active space. Also in the right-click menu of its half");
    sampleBox.onChange = [this]
    {
        if (updating) return;
        const int i = sampleBox.getSelectedItemIndex();
        if (i < 0 || i >= (int) model.library.size()) return;
        model.setSpaceSample (model.activeSpace, model.library[(size_t) i]->id);
    };
    loadBtn.setTooltip ("Load audio files into the library (or drop them on a half of the field): the first goes to the active space "
                        "(and to the other space if it has no sound)");
    loadBtn.onClick = [this] { if (onLoadSamples) onLoadSamples(); };
    deleteSampleBtn.setTooltip ("Remove the sample shown in the menu from the library (the file stays): a space that plays it takes the next one");
    deleteSampleBtn.onConfirm = [this]
    {
        const int i = sampleBox.getSelectedItemIndex();
        if (i >= 0 && i < (int) model.library.size()) model.deleteSample (model.library[(size_t) i]->id);
    };
    deleteAllBtn.setTooltip ("Empty the library (the files stay)");
    deleteAllBtn.onConfirm = [this] { model.deleteAllSamples(); };
    add ({ &sampleLbl, &sampleBox, &loadBtn, &deleteSampleBtn, &deleteAllBtn });
    // the region of the active space: host parameters, so a drag, Full and the double-click are gestures
    region.editor.onGestureStart = [this] { regionSpace = model.activeSpace; regionGesture (true); };
    region.editor.onGestureEnd = [this] { regionGesture (false); };
    region.editor.onChange = [this] (float s0, float e0)
    {
        auto q = [] (float v) { return std::round (v * 1000.0f) / 1000.0f; };
        model.setRegion (regionSpace, q (s0), q (e0));
        syncRegion();
    };
    region.editor.onReset = [this]
    {
        model.notifyToast ("Space " + String (kSpaceNames[regionSpace]) + u8 (": region reset to the whole sample (0% \xe2\x80\x93 100%)."));
    };
    add ({ &region });

    // ---------------- pitch grid of the active space on the Red box's rate axis (decision 23), Lauki's selectors
    gridLbl.setText ("Grid");
    for (int i = 0; i < ixi::kNumPitchGrids; ++i) gridBox.addItem (ixi::kPitchGridNames[i], i + 1);
    gridBox.setTooltip ("What the Red box (rate) of the active space sticks to. Scale and Harmonic also keep every grain's rate on the grid.");
    gridBox.onChange = [this]
    {
        const int g = gridBox.getSelectedId() - 1;
        if (updating || g < 0) return;
        const int s = model.activeSpace;
        model.setPitchGrid (s, (ixi::PitchGrid) g);
        static const char* msg[] = { "pitch grid off: the Red box moves freely.",
                                     "the Red box snaps to the cent marks.",
                                     "every grain plays in the scale (root = the sample's own pitch, rate 1).",
                                     "every grain plays on the harmonic series of rate 1/8 (the sample's own pitch is h8)." };
        model.notifyToast ("Space " + String (kSpaceNames[s]) + ": " + msg[g]);
    };
    for (int i = 0; i < ixi::kNumScales; ++i) scaleBox.addItem (ixi::kScales[i].name, i + 1);
    scaleBox.setTooltip ("Scale for the Scale grid. Its root is the sample's own pitch (rate 1).");
    scaleBox.onChange = [this]
    {
        const int sc = scaleBox.getSelectedId() - 1;
        if (updating || sc < 0) return;
        const int s = model.activeSpace;
        model.setScale (s, sc);
        model.notifyToast ("Space " + String (kSpaceNames[s]) + " scale: " + ixi::kScales[sc].name + ".");
    };
    pitchLbl.setText ("Pitch grid (Red box)");
    add ({ &pitchLbl, &gridLbl, &gridBox, &scaleBox });

    // ---------------- SAMPLING (from Lauki)
    add ({ &samplingHead, &recBadge, &recMeter });
    recMeter.setTooltip ("Level of the chosen source (the amber mark is the Start at level)");
    recSourceLbl.setText ("Source");
    for (int i = 0; i < kNumRecSources; ++i) recSourceBox.addItem (kRecSourceNames[i], i + 1);
    recSourceBox.setTooltip ("What to record: an input of the sound card (in a plugin, of the host), GrainBox's output or both");
    recSourceBox.onChange = [this] { if (! updating) model.setRecSource ((RecSource) recSourceBox.getSelectedItemIndex()); };
    recGainLbl.setText ("Gain");
    recGain.setRange (kRecGainMinDb, kRecGainMaxDb, 0.0);   // pixel by pixel (guide §3); shown to 0.1 dB
    recGain.setTooltip ("Level of the chosen source before the meter and Start at (one value per source; double-click = default). "
                        "The GrainBox output sources start at +" + String (kRecOutputLossDb, 1)
                        + " dB, so a recording of the output plays back at the level it had");
    recGain.onValueChange = [this]
    {
        if (updating) return;
        model.setRecGainDb (model.recSource(), (float) recGain.getValue());
    };
    recStartLbl.setText ("Start at");
    recThreshold.setRange (kRecThresholdOff, 0.0, 0.0);   // pixel by pixel; shown to 1 dB
    recThreshold.setTooltip ("Wait until the sound reaches this level (all the way left = start at once)");
    recThreshold.onValueChange = [this] { if (! updating) model.setRecThresholdDb ((float) recThreshold.getValue()); };
    recBtn.setTooltip ("Start / stop sampling (R): saved to Music/GrainBox/recordings, added to the library and given to the active space");
    recBtn.onClick = [this] { model.toggleRecorder(); };
    add ({ &recSourceLbl, &recSourceBox, &recGainLbl, &recGain, &recGainVal, &recStartLbl, &recThreshold, &recStartVal, &recBtn });

    // ---------------- SESSIONS, then SETTINGS (guide §5: reset to default is the last row of SETTINGS)
    add ({ &sessionsHead, &sessionsBadge, &sessionRow, &settingsHead, &resetBtn });
    resetBtn.setTooltip ("Back to the default settings (keeps the samples and the session list)");
    resetBtn.onConfirm = [this] { model.resetToDefault(); };
    // the title lines fold their cards: their parts let the click through to the panel
    for (Component* c : std::initializer_list<Component*> { &samplingHead, &recBadge, &recMeter, &sessionsHead, &sessionsBadge, &settingsHead })
        c->setInterceptsMouseClicks (false, false);
    sessionRow.onSelect = [this] (int i) { const auto msg = model.selectSession (i); model.notifyToast (msg, model.store.messageIsError); };
    sessionRow.onRemove = [this] (int i) { const auto msg = model.store.remove (i); model.notifyToast (msg, model.store.messageIsError); rebuildSessions(); };
    sessionRow.setNewSessionTooltip ("Start from scratch: the boxes in the default layout, whole sounds, the default settings, no background images (keeps the samples)");
    sessionRow.onSave = [this] { if (onSaveSession) onSaveSession(); };
    sessionRow.onImport = [this] { if (onImportSession) onImportSession(); };
    sessionRow.onNew = [this] { model.newSession(); };
    bgLbl.setText ("Background");
    for (int s = 0; s < NUM_SPACES; ++s)
    {
        bgBtn[s].setButtonText (kSpaceNames[s]);
        bgBtn[s].setFontPx (10.0f);
        bgBtn[s].onClick = [this, s] { openColourPicker (s); };
        addAndMakeVisible (bgBtn[s]);
    }
    guidesBtn.setTooltip ("Show or hide the waveforms, the pitch grids, the space names and the hints on the field (G)");
    guidesBtn.onClick = [this] { if (onToggleGuides) onToggleGuides(); };
    add ({ &bgLbl, &guidesBtn });
    // the active space's background image: a score, a graphic score, a map, a photo to play over (decision 31)
    imageBtn.setTooltip ("A picture behind the active space's half (PNG or JPG): a score, a graphic score, a map or a photo to play over. "
                         "It is only seen, it does not change the sound. You can also drop it on the half");
    imageBtn.onClick = [this] { if (onLoadImage) onLoadImage(); };
    imageX.setTooltip ("Remove the image");
    imageX.onClick = [this] { model.removeImage (model.activeSpace); };
    amountLbl.setText ("Amount");
    imageAmount.setRange (0.0, 100.0, 0.0);   // pixel by pixel; shown to 1 %
    imageAmount.setDoubleClickReturnValue (true, ixi::BackImage::kDefaultAmount * 100.0);
    imageAmount.setTooltip ("How much of the image is mixed with the background colour (double-click: 35 %)");
    imageAmount.onValueChange = [this] { if (! updating) model.setImageAmount (model.activeSpace, (float) imageAmount.getValue() / 100.0f); };
    fitLbl.setText ("Fit");
    // Stretch: the image takes the half's shape, each box stays on the same point of it. Crop: it keeps its proportions
    imageFit.onChange = [this] (bool crop) { if (! updating) model.setImageCrop (model.activeSpace, crop); };
    add ({ &imageLbl, &imageBtn, &imageX, &amountLbl, &imageAmount, &amountVal, &fitLbl, &imageFit });
    initRow (marksRow, "Grain marks", "Each grain draws a thin line on the field where it reads the sound");
    marksRow.seg.onChange = [this] (bool on) { if (! updating) { model.grainMarks = on; model.notifySettings(); } };

    initRow (limiterRow, "Limiter", "On: when the output goes over 0 dB it is turned down for a moment, so it does not distort. Under 0 dB it changes nothing");
    limiterRow.seg.onChange = [this] (bool on) { if (! updating) model.setParam ("limiter", on ? 1.0f : 0.0f); };
    addChildComponent (limiterBadge);
    if (model.takeLimiterDb != nullptr) model.takeLimiterDb();   // what it did before the window was open says nothing
    limiterBadge.setTooltip ("The limiter is working: this is how much it turns the output down. Lower Vol, or the Yellow boxes, and it goes");

    model.addListener (this);
    rebuildSampleList();
    rebuildSessions();
    syncRecorder();
    setSize (300, 900);
    syncFromModel();
}

InspectorContent::~InspectorContent() { model.removeListener (this); }

void InspectorContent::openColourPicker (int space)
{
    auto cs = std::make_unique<ColourSelector> (ColourSelector::showColourspace | ColourSelector::showSliders);
    cs->setCurrentColour (model.background[(size_t) space], dontSendNotification);
    cs->setSize (240, 260);
    wheelOnlyScrolls (*cs);   // its sliders were not there when the editor was made
    struct L : ChangeListener
    {
        Model& m;
        int s;
        L (Model& x, int sp) : m (x), s (sp) {}
        void changeListenerCallback (ChangeBroadcaster* b) override
        {
            m.background[(size_t) s] = static_cast<ColourSelector*> (b)->getCurrentColour().withAlpha (1.0f);
            m.notifySettings();
        }
    };
    static std::unique_ptr<L> listener;
    listener = std::make_unique<L> (model, space);
    cs->addChangeListener (listener.get());
    CallOutBox::launchAsynchronously (std::move (cs), bgBtn[space].getScreenBounds(), nullptr);
}

void InspectorContent::rebuildSampleList()
{
    const ScopedValueSetter<bool> svs (updating, true);
    sampleBox.clear (dontSendNotification);
    for (size_t i = 0; i < model.library.size(); ++i) sampleBox.addItem (model.library[i]->name, (int) i + 1);
    deleteAllBtn.setEnabled (! model.library.empty());
}

void InspectorContent::rebuildSessions()
{
    const ScopedLock sl (model.store.lock);
    const auto names = model.store.displayNames();
    const int sel = model.store.selectedIndex();
    sessionRow.setSessions (names, sel);
    // closed, the title line says which session it is (guide §3): its name without .json, cut with ... when long
    String t = names.isEmpty() ? String ("No sessions") : sel < 0 ? String ("None selected")
                                                                  : names[sel].upToLastOccurrenceOf (".json", false, true);
    if (t.length() > 26) t = t.substring (0, 25) + String::fromUTF8 ("\xe2\x80\xa6");
    sessionsBadge.set (t, sel >= 0 ? Badge::Tone::info : Badge::Tone::neutral, false);
    sessionsBadge.setVisible (! isCardOpen (Model::FoldSessions));
    if (! cards.empty()) resized();   // the badge's width
    relayoutIfFoldsChanged();
}

void InspectorContent::relayoutIfFoldsChanged()
{
    // the plugin state was restored (or the host loaded a project): the cards as they were left
    if (laidOutOpen == model.cardOpen || cards.empty()) return;
    sessionsBadge.setVisible (! isCardOpen (Model::FoldSessions));
    resized();
    if (onHeightChanged) onHeightChanged();
}

void InspectorContent::setCardOpen (int card, bool open)
{
    if (card < 0 || card >= Model::NumFoldCards || model.cardOpen[(size_t) card] == open) return;
    model.cardOpen[(size_t) card] = open;
    sessionsBadge.setVisible (! isCardOpen (Model::FoldSessions));
    resized();
    if (onHeightChanged) onHeightChanged();
}

void InspectorContent::mouseUp (const MouseEvent& e)
{
    if (e.mouseWasDraggedSinceMouseDown()) return;
    for (int c = 0; c < Model::NumFoldCards; ++c)
        if (foldLines[(size_t) c].contains (e.getPosition())) { setCardOpen (c, ! isCardOpen (c)); return; }
}

void InspectorContent::mouseMove (const MouseEvent& e)
{
    bool over = false;
    for (auto& r : foldLines) over |= r.contains (e.getPosition());
    setMouseCursor (over ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
}

void InspectorContent::syncFromModel()
{
    relayoutIfFoldsChanged();
    const ScopedValueSetter<bool> svs (updating, true);
    const int s = model.activeSpace;
    const bool on = model.isSpaceOn (s);
    spaceSeg.setSelected (s);
    spaceBadge.set ("SPACE " + String (kSpaceNames[s]) + (on ? "" : " OFF"), on ? Badge::Tone::info : Badge::Tone::neutral);
    if (const int bw = spaceBadge.getIdealWidth(); bw != spaceBadge.getWidth() && ! cards.empty())   // "SPACE B OFF" is wider
        spaceBadge.setBounds (spaceBadge.getRight() - bw, spaceBadge.getY(), bw, spaceBadge.getHeight());
    spaceBadge.setTooltip (s == 0 ? "The left half of the field" : "The right half of the field");
    onRow.seg.setState (on);
    {
        // the active space's image rows (decision 31)
        const auto& im = model.images[(size_t) s];
        imageLbl.setText ("Image " + String (kSpaceNames[s]));
        String name = im.has() ? im.name : String ("Load Image");
        if (name.length() > 22) name = name.substring (0, 21) + u8 (IXI_ELLIPSIS);
        imageBtn.setButtonText (name);
        imageAmount.setValue (im.amount * 100.0, dontSendNotification);
        amountVal.setText (String (roundToInt (im.amount * 100.0f)) + " %");
        imageFit.setState (im.crop);
        if (im.has() != laidOutImage) { laidOutImage = im.has(); resized(); if (onHeightChanged) onHeightChanged(); }
    }

    int sampleIdx = -1;
    for (size_t i = 0; i < model.library.size(); ++i) if (model.library[i]->id == model.spaceSampleId[(size_t) s]) sampleIdx = (int) i;
    if (sampleIdx >= 0) sampleBox.setSelectedItemIndex (sampleIdx, dontSendNotification);
    else sampleBox.setSelectedId (0, dontSendNotification);
    if (sampleIdx < 0 && model.pending[(size_t) s]) sampleBox.setText (model.spaceSampleName (s), dontSendNotification);
    else if (sampleIdx < 0 && ! model.library.empty()) sampleBox.setText ("(none)", dontSendNotification);
    deleteSampleBtn.setEnabled (sampleIdx >= 0);
    deleteAllBtn.setEnabled (! model.library.empty());
    syncRegion();

    for (int i = 0; i < NUM_SPACES; ++i)
    {
        const auto c = model.background[(size_t) i];
        bgBtn[i].setStyle ({ c, c.brighter (0.1f), line, c.getPerceivedBrightness() < 0.5f ? Colours::white : slate700 });
        bgBtn[i].setTooltip ("Colour of space " + String (kSpaceNames[i]) + (i == 0 ? " (left half)" : " (right half)") + " #"
                             + c.toDisplayString (false).toLowerCase() + ". Click to change it");
    }
    const auto grid = model.pitchGrid (s);
    gridBox.setSelectedId ((int) grid + 1, dontSendNotification);
    scaleBox.setSelectedId (model.scaleIndex (s) + 1, dontSendNotification);
    enableMenu (scaleBox, grid == ixi::PitchGrid::Scale);
    guidesBtn.setButtonText (model.guidesVisible ? "Hide Guides (G)" : "Show Guides (G)");
    guidesBtn.setStyle (model.guidesVisible ? Btn::normal() : Btn::active());
    marksRow.seg.setState (model.grainMarks);
    limiterRow.seg.setState (model.isLimiterOn());
}

void InspectorContent::syncRegion()
{
    const int s = model.activeSpace;
    const auto [c0, c1] = model.region (s);
    const auto* item = model.spaceSample (s);
    static const std::vector<float> none;
    region.editor.setPeaks (item != nullptr ? item->id : 0, item != nullptr ? item->peaks : none);
    region.setValues (c0, c1, item != nullptr ? item->duration : 0.0);
}

void InspectorContent::regionGesture (bool begin)
{
    for (auto* p : { model.parameter (clipStartId (regionSpace)), model.parameter (clipEndId (regionSpace)) })
        if (begin) p->beginChangeGesture(); else p->endChangeGesture();
}

void InspectorContent::enableMenu (ComboBox& box, bool on)
{
    // disabled with the keyboard in it (Source chosen, then R) it would take the shortcuts with it: the field has them back first
    if (! on && box.hasKeyboardFocus (true))
        if (auto* editor = findParentComponentOfClass<AudioProcessorEditor>()) editor->grabKeyboardFocus();
    box.setEnabled (on);
}

void InspectorContent::syncRecorder()
{
    const ScopedValueSetter<bool> svs (updating, true);
    const bool active = model.isRecorderActive();
    recSourceBox.setSelectedItemIndex ((int) model.recSource(), dontSendNotification);
    enableMenu (recSourceBox, ! active);
    const float gdb = model.recGainDb (model.recSource());
    recGain.setDoubleClickReturnValue (true, defaultRecGainDb ((int) model.recSource()));
    recGain.setValue (gdb, dontSendNotification);
    recGainVal.setText ((gdb > 0.05f ? "+" : "") + String (std::abs (gdb) < 0.05f ? 0.0f : gdb, 1) + " dB");
    const float thr = model.recThresholdDb();
    recThreshold.setValue (thr, dontSendNotification);
    recStartVal.setText (thr <= kRecThresholdOff + 0.5f ? String ("off") : String (roundToInt (thr)) + " dB");
    lastRecTick = 0;
    tick();
}

void InspectorContent::tick()
{
    const double now = Time::getMillisecondCounterHiRes();
    // the limiter: how much it takes off, the most of the last second, so that it can be read
    const float reduction = model.takeLimiterDb != nullptr ? model.takeLimiterDb() : 0.0f;
    if (reduction <= shownReduction || now - shownReductionAt > 1000.0)
    {
        shownReduction = reduction;
        shownReductionAt = now;
        limiterBadge.setVisible (limiterWorks() && isCardOpen (Model::FoldSettings));
        if (limiterWorks()) limiterBadge.set (String (reduction, 1) + " dB", Badge::Tone::warn);
    }
    float l = 0, r = 0;
    model.recorder.takePeaks (l, r);
    recMeter.update (l, r, model.recorder.sourceIsStereo (model.recSource()), model.recThresholdDb(), 1.0 / 15.0);

    if (now - lastRecTick >= 250)
    {
        lastRecTick = now;
        const auto st = model.recorder.getState();
        const double secs = model.recorder.recordedSeconds();
        const String t = String ((int) secs / 60) + ":" + String (std::fmod (secs, 60.0), 1).paddedLeft ('0', 4);
        recBlink = ! recBlink;
        if (st == SampleRecorder::State::Recording)
        {
            recBadge.set (u8 ("\xe2\x97\x8f REC ") + t, Badge::Tone::bad);
            recBtn.setStyle (Btn::rec());
            recBtn.setButtonText (u8 (recBlink ? "\xe2\x96\xa0 " : "   ") + "Stop (R)");
        }
        else if (st == SampleRecorder::State::Waiting)
        {
            recBadge.set ("WAITING", Badge::Tone::warn);
            recBtn.setStyle (Btn::active());
            recBtn.setButtonText (u8 ("Waiting\xe2\x80\xa6 (R to cancel)"));
        }
        else
        {
            recBadge.set ("READY", Badge::Tone::neutral);
            recBtn.setStyle (Btn::danger());
            recBtn.setButtonText (u8 ("\xe2\x97\x8f Sample (R)"));
        }
        const int bw = recBadge.getIdealWidth();
        if (recBadge.getWidth() != bw && ! cards.empty())
            recBadge.setBounds (recBadge.getRight() - bw, recBadge.getY(), bw, recBadge.getHeight());
        // On / Off, the grid and the region can change from the host (automation): keep the card in step
        const int s = model.activeSpace;
        if (onRow.seg.getState() != model.isSpaceOn (s) || limiterRow.seg.getState() != model.isLimiterOn() || gridBox.getSelectedId() != (int) model.pitchGrid (s) + 1
            || scaleBox.getSelectedId() != model.scaleIndex (s) + 1)
            syncFromModel();
        syncRegion();
    }
}

void InspectorContent::paint (Graphics& g)
{
    for (auto& c : cards) paintCard (g, c);
    for (auto& [ci, y] : separators) if (ci < (int) cards.size()) paintSeparator (g, cards[(size_t) ci], y);
    // the fold triangles (8 px) before the titles: closed points right, open points down
    g.setColour (muted);
    for (int c = 0; c < Model::NumFoldCards; ++c)
    {
        const auto line = foldLines[(size_t) c];
        if (line.isEmpty()) continue;
        const float x = (float) line.getX() + 10.0f, cy = (float) line.getCentreY();   // the cards' inner margin
        Path p;
        if (isCardOpen (c)) p.addTriangle (x, cy - 2.5f, x + 8.0f, cy - 2.5f, x + 4.0f, cy + 3.0f);
        else p.addTriangle (x + 1.5f, cy - 4.0f, x + 1.5f, cy + 4.0f, x + 7.0f, cy);
        g.fillPath (p);
    }
}

void InspectorContent::resized()
{
    const int W = getWidth();
    laidOutOpen = model.cardOpen;
    cards.clear();
    separators.clear();
    constexpr int cardGap = 6, cardPad = 8, btnH = 24, rowH = 24;
    int y = cardGap;
    const int x0 = 8, cw = W - 16, ix = x0 + 10, iw = cw - 20;
    auto sep = [&] { y += 6; separators.push_back ({ (int) cards.size(), y }); y += 5; };
    auto head = [&] (Heading& h, Badge* b)
    {
        h.setBounds (ix, y, h.getIdealWidth(), 14);
        if (b != nullptr) { const int bw = b->getIdealWidth(); b->setBounds (ix + iw - bw, y - 1, bw, 16); }
        y += 14 + 6;
    };
    auto row = [&] (ToggleRow& r)
    {
        r.name.setBounds (ix, y + 2, iw - 84, 20);
        r.seg.setBounds (ix + iw - 76, y + 2, 76, 20);
        y += rowH;
    };
    auto labelled = [&] (Txt& lbl, Component& c, Component* value, int lw, int vw, int h)
    {
        lbl.setBounds (ix, y, lw, h);
        if (value != nullptr) value->setBounds (ix + iw - vw, y, vw, h);
        c.setBounds (ix + lw + 6, y, iw - lw - 6 - (value != nullptr ? vw + 6 : 0), h);
        y += h;
    };

    // ---- SPACE
    int top = y;
    y += cardPad;
    head (spaceHead, &spaceBadge);
    {
        spaceLbl.setBounds (ix, y + 2, 44, 20);
        spaceSeg.setBounds (ix + 50, y + 2, 76, 20);
        onRow.name.setBounds (ix + 140, y + 2, iw - 140 - 84, 20);
        onRow.seg.setBounds (ix + iw - 76, y + 2, 76, 20);
        y += rowH;
    }
    sep();
    labelled (sampleLbl, sampleBox, nullptr, 44, 0, 24);
    y += 5;
    {
        auto r = Rectangle<int> (ix, y, iw, btnH);
        const int small = (iw - 12) / 4;
        deleteAllBtn.setBounds (r.removeFromRight (small));
        r.removeFromRight (6);
        deleteSampleBtn.setBounds (r.removeFromRight (small));
        r.removeFromRight (6);
        loadBtn.setBounds (r);
        y += btnH;
    }
    sep();
    region.setBounds (ix, y, iw, ixi::ui::RegionSection::kHeight);
    y += ixi::ui::RegionSection::kHeight;
    // the pitch grid of the active space (decision 23): its own part of the card, under a line and a title
    sep();
    pitchLbl.setBounds (ix, y, iw, 16);
    y += 18;
    {
        // the Grid row as the other apps: label, grid menu (92 px), scale menu (the rest)
        auto r = Rectangle<int> (ix, y, iw, 22);
        gridLbl.setBounds (r.removeFromLeft (gridLbl.getIdealWidth()));
        r.removeFromLeft (6);
        gridBox.setBounds (r.removeFromLeft (92));
        r.removeFromLeft (6);
        scaleBox.setBounds (r);
        y += 22 + cardPad;
    }
    cards.push_back ({ x0, top, cw, y - top });
    y += cardGap;

    // a folding card's title line (guide §3): the whole line is the click target; closed, only that line is left
    constexpr int tri = 12;   // the triangle (8 px) and its gap before the title
    auto foldHead = [&] (int card, Heading& h)
    {
        foldLines[(size_t) card] = { x0, y - cardPad, cw, 14 + 2 * cardPad };
        h.setBounds (ix + tri, y, h.getIdealWidth(), 14);
    };
    auto showAll = [] (std::initializer_list<Component*> cs, bool on) { for (auto* c : cs) c->setVisible (on); };

    // ---- SAMPLING (folds; the meter and the badge stay on its title line)
    top = y;
    y += cardPad;
    {
        foldHead (Model::FoldSampling, samplingHead);
        const int bw = recBadge.getIdealWidth();
        recBadge.setBounds (ix + iw - bw, y - 1, bw, 16);
        const int titleW = tri + samplingHead.getIdealWidth() + 8;
        const int slotW = (int) std::ceil (textWidth (mono (9.0f), u8 ("\xe2\x97\x8f REC 0:00.0"))) + 14;
        recMeter.setBounds (ix + titleW, y + 2, iw - titleW - slotW - 8, 10);
        y += 14;
    }
    const bool samplingOpen = isCardOpen (Model::FoldSampling);
    showAll ({ &recSourceLbl, &recSourceBox, &recGainLbl, &recGain, &recGainVal, &recStartLbl, &recThreshold, &recStartVal, &recBtn }, samplingOpen);
    if (samplingOpen)
    {
        y += 6;
        labelled (recSourceLbl, recSourceBox, nullptr, 52, 0, 22);
        y += 6;
        labelled (recGainLbl, recGain, &recGainVal, 52, 50, 20);
        y += 1;   // sliders in a row are closer (guide §3 "Side panel measures")
        labelled (recStartLbl, recThreshold, &recStartVal, 52, 50, 20);
        y += 6;
        recBtn.setBounds (ix, y, iw, 26);
        y += 26;
    }
    y += cardPad;
    cards.push_back ({ x0, top, cw, y - top });
    y += cardGap;

    // ---- SESSIONS (folds; closed, a badge with the session's name)
    top = y;
    y += cardPad;
    foldHead (Model::FoldSessions, sessionsHead);
    {
        const int bw = std::min (iw - tri - sessionsHead.getIdealWidth() - 8, sessionsBadge.getIdealWidth());
        sessionsBadge.setBounds (ix + iw - bw, y - 1, bw, 16);
        y += 14;
    }
    sessionRow.setVisible (isCardOpen (Model::FoldSessions));
    if (isCardOpen (Model::FoldSessions))
    {
        y += 6;
        sessionRow.setBounds (ix, y, iw, ixi::SessionRow::idealHeight);
        y += ixi::SessionRow::idealHeight;
    }
    y += cardPad;
    cards.push_back ({ x0, top, cw, y - top });
    y += cardGap;

    // ---- SETTINGS (folds; no badge: GrainBox's pitch grids are in the SPACE card, decision 23)
    top = y;
    y += cardPad;
    foldHead (Model::FoldSettings, settingsHead);
    y += 14;
    const bool settingsOpen = isCardOpen (Model::FoldSettings);
    showAll ({ &bgLbl, &bgBtn[0], &bgBtn[1], &guidesBtn, &marksRow.name, &marksRow.seg, &limiterRow.name, &limiterRow.seg, &resetBtn, &imageLbl, &imageBtn }, settingsOpen);
    if (! settingsOpen)
        for (auto* c : std::initializer_list<Component*> { &imageX, &amountLbl, &imageAmount, &amountVal, &fitLbl, &imageFit }) c->setVisible (false);
    if (settingsOpen)
    {
    y += 6;
    {
        const int half = (iw - 6) / 2;
        // Background: one swatch per space (decision 24), the space's letter in it
        bgLbl.setBounds (ix, y, 66, btnH);
        bgBtn[0].setBounds (ix + 68, y + 2, 26, btnH - 4);
        bgBtn[1].setBounds (ix + 98, y + 2, 26, btnH - 4);
        guidesBtn.setBounds (ix + iw - half, y, half, btnH);
        y += btnH;
    }
    {
        // Image A / B: Load Image (or its name) and x; with an image, Amount and Fit (guide §3)
        const bool has = model.images[(size_t) model.activeSpace].has();
        laidOutImage = has;
        y += 4;
        imageLbl.setBounds (ix, y, 66, 22);
        imageX.setVisible (has);
        if (has) imageX.setBounds (ix + iw - 22, y, 22, 22);
        imageBtn.setBounds (ix + 68, y, iw - 68 - (has ? 28 : 0), 22);
        y += 22;
        for (auto* c : std::initializer_list<Component*> { &amountLbl, &imageAmount, &amountVal, &fitLbl, &imageFit }) c->setVisible (has);
        if (has)
        {
            y += 6;
            labelled (amountLbl, imageAmount, &amountVal, 66, 44, 20);
            y += 6;
            fitLbl.setBounds (ix, y, 66, 20);
            const int fw = imageFit.getIdealWidth();
            imageFit.setBounds (ix + iw - fw, y, fw, 20);
            y += 20;
        }
    }
    sep();
    y -= 2;
    row (marksRow);
    limiterBadge.setBounds (ix + 50, y + 4, 58, 16);
    row (limiterRow);
    sep();
    resetBtn.setBounds (ix + iw - 104, y, 104, 20);   // the last row, on the right (guide §5)
    y += 20;
    }
    y += cardPad;
    cards.push_back ({ x0, top, cw, y - top });
    y += cardGap;
    limiterBadge.setVisible (limiterWorks() && settingsOpen);
    contentHeight = y;
    tick();
    repaint();
}

} // namespace grainbox
