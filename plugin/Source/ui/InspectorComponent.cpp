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

// ---------------------------------------------------------------- RegionComponent (from Slicer)
void RegionComponent::paint (Graphics& g)
{
    const auto W = (float) getWidth(), H = (float) getHeight();
    g.fillAll (slate100);
    const int s = model.activeSpace;
    // waveform overview of the whole sound (110 bars, violet -> pink -> orange)
    const auto* item = model.spaceSample (s);
    if (item == nullptr || item->peaks.empty())
    {
        g.setColour (slate300);
        g.drawHorizontalLine ((int) (H * 0.5f), 0.0f, W);
    }
    else
    {
        ColourGradient grad (Colour (0xff7c3aed), 0, 0, Colour (0xfff97316), W, 0, false);
        grad.addColour (0.5, Colour (0xffec4899));
        g.setGradientFill (grad);
        constexpr int bars = 110;
        const float barW = W / bars, cy = H * 0.5f;
        const auto& pk = item->peaks;
        for (int i = 0; i < bars; ++i)
        {
            const size_t a = (size_t) i * pk.size() / bars, e = std::max (a + 1, (size_t) (i + 1) * pk.size() / bars);
            float mx = 0;
            for (size_t j = a; j < e && j < pk.size(); ++j) mx = std::max (mx, pk[j]);
            const float amp = std::max (0.06f, mx) * (H * 0.82f);
            g.fillRect ((float) i * barW, cy - amp * 0.5f, std::max (1.0f, barW - 0.6f), amp);
        }
    }

    const auto [c0, c1] = model.region (s);
    const float xs = valueToX (c0), xe = valueToX (c1);
    g.setColour (slate900.withAlpha (0.35f));
    g.fillRect (0.0f, 0.0f, xs, H);
    g.fillRect (xe, 0.0f, W - xe, H);
    g.setColour (Colour (drag == Drag::band ? 0x3d2563ebu : hoverBand ? 0x332563ebu : 0x1f3b82f6u));
    g.fillRect (xs, 0.0f, xe - xs, H);
    g.setColour (blue.withAlpha (0.45f));
    g.fillRect (xs, 0.0f, xe - xs, 1.0f);
    g.fillRect (xs, H - 1.0f, xe - xs, 1.0f);
    for (float v : { c0, c1 })
    {
        const float x = valueToX (v);
        auto thumb = Rectangle<float> (x - kThumbW * 0.5f, 0.0f, kThumbW, H);
        g.setColour (slate900);
        g.fillRect (thumb);
        g.setColour (Colours::white);
        g.drawRect (thumb, 1.0f);
    }
    g.setColour (slate300);
    g.drawRect (getLocalBounds(), 1);
}

RegionComponent::Drag RegionComponent::hitTestDrag (Point<float> p) const
{
    const auto [c0, c1] = model.region (model.activeSpace);
    const float xs = valueToX (c0), xe = valueToX (c1);
    const bool onStart = std::abs (p.x - xs) <= kThumbW * 0.5f;
    const bool onEnd = std::abs (p.x - xe) <= kThumbW * 0.5f;
    if (onStart && onEnd)
    {
        if (std::abs (xe - xs) < 1.0f) return c0 > 0.5f ? Drag::start : Drag::end;
        return p.x < (xs + xe) * 0.5f ? Drag::start : Drag::end;
    }
    if (onStart) return Drag::start;
    if (onEnd) return Drag::end;
    if (p.x >= xs && p.x <= xe) return Drag::band;
    return Drag::none;
}

void RegionComponent::mouseMove (const MouseEvent& e)
{
    const auto d = hitTestDrag (e.position);
    const bool band = d == Drag::band;
    setMouseCursor (d == Drag::start || d == Drag::end ? MouseCursor::LeftRightResizeCursor
                    : band ? MouseCursor::DraggingHandCursor : MouseCursor::NormalCursor);
    if (band != hoverBand) { hoverBand = band; repaint(); }
}

void RegionComponent::gesture (bool begin)
{
    for (auto* p : { model.parameter (clipStartId (dragSpace)), model.parameter (clipEndId (dragSpace)) })
        if (begin) p->beginChangeGesture(); else p->endChangeGesture();
}

void RegionComponent::mouseDown (const MouseEvent& e)
{
    drag = hitTestDrag (e.position);
    if (drag == Drag::none) return;
    dragSpace = model.activeSpace;
    const auto [c0, c1] = model.region (dragSpace);
    dragStartX = e.position.x; origStart = c0; span = c1 - c0;
    gesture (true);
    mouseDrag (e);
}

void RegionComponent::mouseDrag (const MouseEvent& e)
{
    if (drag == Drag::none) return;
    const auto [c0, c1] = model.region (dragSpace);
    auto q = [] (float v) { return std::round (v * 1000.0f) / 1000.0f; };
    if (drag == Drag::start) model.setRegion (dragSpace, jlimit (0.0f, c1 - MIN_REGION, q (xToValue (e.position.x))), c1);
    else if (drag == Drag::end) model.setRegion (dragSpace, c0, jlimit (c0 + MIN_REGION, 1.0f, q (xToValue (e.position.x))));
    else
    {
        const float dx = (e.position.x - dragStartX) / std::max (1.0f, (float) getWidth() - kThumbW);
        const float ns = jlimit (0.0f, std::max (0.0f, 1.0f - span), q (origStart + dx));
        model.setRegion (dragSpace, ns, std::min (1.0f, ns + span));
    }
    repaint();
}

void RegionComponent::mouseUp (const MouseEvent&)
{
    if (drag == Drag::none) return;
    gesture (false);
    drag = Drag::none;
    repaint();
}

void RegionComponent::mouseDoubleClick (const MouseEvent& e)
{
    if (hitTestDrag (e.position) != Drag::band) return;
    dragSpace = model.activeSpace;
    gesture (true);
    model.setRegion (dragSpace, 0.0f, 1.0f);
    gesture (false);
    model.notifyToast (u8 ("Region reset to the whole sample (0% \xe2\x80\x93 100%)."));
    repaint();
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
InspectorContent::InspectorContent (Model& m, AudioProcessorValueTreeState& a) : region (m), model (m), apvts (a)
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
    initRow (onRow, "On", "An off space plays no grains (its sound fades out). Right-click its half on the field: on / off");
    onRow.seg.onChange = [this] (bool on)
    {
        if (updating) return;
        model.setSpaceOn (model.activeSpace, on);
        model.notifyToast ("Space " + String (kSpaceNames[model.activeSpace]) + (on ? " on." : " off."));
    };

    sampleLbl.setText ("Sample");
    sampleBox.setTextWhenNoChoicesAvailable ("No samples");
    sampleBox.setTextWhenNothingSelected ("No samples");
    sampleBox.setTooltip ("The sound of the active space");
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
    regionLbl.setText ("Region (Start / Len)");
    add ({ &regionLbl, &region, &regionIn, &regionLen, &regionOut });

    // ---------------- PITCH: the grid of the active space on the Red box's rate axis (decision 23), Lauki's selectors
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
    add ({ &pitchHead, &pitchBadge, &gridLbl, &gridBox, &scaleBox });

    // ---------------- SAMPLING (from Lauki)
    add ({ &samplingHead, &recBadge, &recMeter });
    recMeter.setTooltip ("Level of the chosen source (the amber mark is the Start at level)");
    recSourceLbl.setText ("Source");
    for (int i = 0; i < kNumRecSources; ++i) recSourceBox.addItem (kRecSourceNames[i], i + 1);
    recSourceBox.setTooltip ("What to record: an input of the sound card (in a plugin, of the host), GrainBox's output or both");
    recSourceBox.onChange = [this] { if (! updating) model.setRecSource ((RecSource) recSourceBox.getSelectedItemIndex()); };
    recStartLbl.setText ("Start at");
    recThreshold.setRange (kRecThresholdOff, 0.0, 1.0);
    recThreshold.setTooltip ("Wait until the sound reaches this level (all the way left = start at once)");
    recThreshold.onValueChange = [this] { if (! updating) model.setRecThresholdDb ((float) recThreshold.getValue()); };
    recBtn.setTooltip ("Start / stop sampling (R): saved to Music/GrainBox/recordings, added to the library and given to the active space");
    recBtn.onClick = [this] { model.toggleRecorder(); };
    add ({ &recSourceLbl, &recSourceBox, &recStartLbl, &recThreshold, &recStartVal, &recBtn });

    // ---------------- SETTINGS & SESSIONS (ixi template: sessions first)
    add ({ &settingsHead, &sessionRow });
    sessionRow.onSelect = [this] (int i) { model.notifyToast (model.selectSession (i)); };
    sessionRow.onRemove = [this] (int i) { model.notifyToast (model.store.remove (i)); rebuildSessions(); };
    sessionRow.onSave = [this] { if (onSaveSession) onSaveSession(); };
    sessionRow.onImport = [this] { if (onImportSession) onImportSession(); };
    sessionRow.onNew = [this] { model.newSession(); };
    sessionRow.onReset = [this] { model.resetToDefault(); };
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
    initRow (marksRow, "Grain marks", "Each grain draws a thin line on the field where it reads the sound");
    marksRow.seg.onChange = [this] (bool on) { if (! updating) { model.grainMarks = on; model.notifySettings(); } };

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
    sessionRow.setSessions (model.store.displayNames(), model.store.selectedIndex());
}

void InspectorContent::syncFromModel()
{
    const ScopedValueSetter<bool> svs (updating, true);
    const int s = model.activeSpace;
    const bool on = model.isSpaceOn (s);
    spaceSeg.setSelected (s);
    spaceBadge.set ("SPACE " + String (kSpaceNames[s]) + (on ? "" : " OFF"), on ? Badge::Tone::info : Badge::Tone::neutral);
    spaceBadge.setTooltip (s == 0 ? "The left half of the field" : "The right half of the field");
    onRow.seg.setState (on);

    int sampleIdx = -1;
    for (size_t i = 0; i < model.library.size(); ++i) if (model.library[i]->id == model.spaceSampleId[(size_t) s]) sampleIdx = (int) i;
    if (sampleIdx >= 0) sampleBox.setSelectedItemIndex (sampleIdx, dontSendNotification);
    else sampleBox.setSelectedId (0, dontSendNotification);
    if (sampleIdx < 0 && model.pending[(size_t) s]) sampleBox.setText (model.spaceSampleName (s), dontSendNotification);
    else if (sampleIdx < 0 && ! model.library.empty()) sampleBox.setText ("(none)", dontSendNotification);
    deleteSampleBtn.setEnabled (sampleIdx >= 0);
    deleteAllBtn.setEnabled (! model.library.empty());
    syncRegionLabels();
    region.repaint();

    for (int i = 0; i < NUM_SPACES; ++i)
    {
        const auto c = model.background[(size_t) i];
        bgBtn[i].setStyle ({ c, c.brighter (0.1f), line, c.getPerceivedBrightness() < 0.5f ? Colours::white : slate700 });
        bgBtn[i].setTooltip ("Colour of space " + String (kSpaceNames[i]) + (i == 0 ? " (left half)" : " (right half)") + " #"
                             + c.toDisplayString (false).toLowerCase() + ". Click to change it");
    }
    const auto grid = model.pitchGrid (s);
    pitchBadge.set ("SPACE " + String (kSpaceNames[s]), Badge::Tone::info);
    pitchBadge.setTooltip ("The grid of the Red box of space " + String (kSpaceNames[s]) + " (each space has its own)");
    gridBox.setSelectedId ((int) grid + 1, dontSendNotification);
    scaleBox.setSelectedId (model.scaleIndex (s) + 1, dontSendNotification);
    scaleBox.setEnabled (grid == ixi::PitchGrid::Scale);
    guidesBtn.setButtonText (model.guidesVisible ? "Hide Guides (G)" : "Show Guides (G)");
    guidesBtn.setStyle (model.guidesVisible ? Btn::normal() : Btn::active());
    marksRow.seg.setState (model.grainMarks);
}

void InspectorContent::syncRegionLabels()
{
    const int s = model.activeSpace;
    const auto [c0, c1] = model.region (s);
    const auto* item = model.spaceSample (s);
    const double d = item != nullptr ? item->duration : 0.0;
    auto pct = [] (float v) { return String (roundToInt (v * 100.0f)) + "%"; };
    regionIn.setText ("In " + String (c0 * d, 2) + "s (" + pct (c0) + ")");
    regionLen.setText ("Len: " + String ((c1 - c0) * d, 2) + "s (" + pct (c1 - c0) + ")");
    regionOut.setText ("Out " + String (c1 * d, 2) + "s (" + pct (c1) + ")");
}

void InspectorContent::syncRecorder()
{
    const ScopedValueSetter<bool> svs (updating, true);
    const bool active = model.isRecorderActive();
    recSourceBox.setSelectedItemIndex ((int) model.recSource(), dontSendNotification);
    recSourceBox.setEnabled (! active);
    const float thr = model.recThresholdDb();
    recThreshold.setValue (thr, dontSendNotification);
    recStartVal.setText (thr <= kRecThresholdOff + 0.5f ? String ("off") : String (roundToInt (thr)) + " dB");
    lastRecTick = 0;
    tick();
}

void InspectorContent::tick()
{
    const double now = Time::getMillisecondCounterHiRes();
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
        if (onRow.seg.getState() != model.isSpaceOn (s) || gridBox.getSelectedId() != (int) model.pitchGrid (s) + 1
            || scaleBox.getSelectedId() != model.scaleIndex (s) + 1)
            syncFromModel();
        syncRegionLabels();
        region.repaint();
    }
}

void InspectorContent::paint (Graphics& g)
{
    for (auto& c : cards) paintCard (g, c);
    for (auto& [ci, y] : separators) if (ci < (int) cards.size()) paintSeparator (g, cards[(size_t) ci], y);
}

void InspectorContent::resized()
{
    const int W = getWidth();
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
    regionLbl.setBounds (ix, y, iw, 16);
    y += 18;
    region.setBounds (ix, y, iw, 26);
    y += 26 + 3;
    regionIn.setBounds (ix, y, iw / 3, 12);
    regionLen.setBounds (ix + iw / 3, y, iw - 2 * (iw / 3), 12);
    regionOut.setBounds (ix + iw - iw / 3, y, iw / 3, 12);
    y += 12 + cardPad;
    cards.push_back ({ x0, top, cw, y - top });
    y += cardGap;

    // ---- PITCH: the Grid row as the other apps (label, grid menu 92 px, scale menu)
    top = y;
    y += cardPad;
    head (pitchHead, &pitchBadge);
    {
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

    // ---- SAMPLING
    top = y;
    y += cardPad;
    {
        const int bw = recBadge.getIdealWidth();
        recBadge.setBounds (ix + iw - bw, y - 1, bw, 16);
        const int titleW = samplingHead.getIdealWidth() + 8;
        samplingHead.setBounds (ix, y, titleW, 14);
        const int slotW = (int) std::ceil (textWidth (mono (9.0f), u8 ("\xe2\x97\x8f REC 0:00.0"))) + 14;
        recMeter.setBounds (ix + titleW, y + 2, iw - titleW - slotW - 8, 10);
        y += 14 + 6;
    }
    labelled (recSourceLbl, recSourceBox, nullptr, 52, 0, 22);
    y += 6;
    labelled (recStartLbl, recThreshold, &recStartVal, 52, 50, 20);
    y += 6;
    recBtn.setBounds (ix, y, iw, 26);
    y += 26 + cardPad;
    cards.push_back ({ x0, top, cw, y - top });
    y += cardGap;

    // ---- SETTINGS & SESSIONS
    top = y;
    y += cardPad;
    head (settingsHead, nullptr);
    sessionRow.setBounds (ix, y, iw, ixi::SessionRow::idealHeight);
    y += ixi::SessionRow::idealHeight;
    sep();
    {
        const int half = (iw - 6) / 2;
        // Background: one swatch per space (decision 24), the space's letter in it
        bgLbl.setBounds (ix, y, 66, btnH);
        bgBtn[0].setBounds (ix + 68, y + 2, 26, btnH - 4);
        bgBtn[1].setBounds (ix + 98, y + 2, 26, btnH - 4);
        guidesBtn.setBounds (ix + iw - half, y, half, btnH);
        y += btnH;
    }
    sep();
    y -= 2;
    row (marksRow);
    y += cardPad - 4;
    cards.push_back ({ x0, top, cw, y - top });
    y += cardGap;
    contentHeight = y;
    tick();
    repaint();
}

} // namespace grainbox
