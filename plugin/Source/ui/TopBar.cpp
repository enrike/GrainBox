// GrainBox — top bar. SPDX-License-Identifier: GPL-3.0-or-later
#include "TopBar.h"
#include "../PluginProcessor.h"
#include "BinaryData.h"

namespace grainbox
{
using namespace juce;
using namespace ixi::ui;

// ---------------------------------------------------------------- VuMeter (as Lauki)
static constexpr float VU_MIN = -48, VU_MAX = 6, VU_FLOOR = -90, VU_FALL = 22;
static constexpr double VU_HOLD_MS = 1500;

float VuMeter::xOf (float db) const
{
    const float left = 14, right = (float) getWidth() - 6;
    return left + (jlimit (VU_MIN, VU_MAX, db) - VU_MIN) / (VU_MAX - VU_MIN) * (right - left);
}

void VuMeter::update (float pl, float pr, double dt)
{
    const double now = Time::getMillisecondCounterHiRes();
    const float lv[2] = { pl > 0 ? 20.0f * std::log10 (pl) : VU_FLOOR, pr > 0 ? 20.0f * std::log10 (pr) : VU_FLOOR };
    for (int i = 0; i < 2; ++i)
    {
        auto& c = chans[i];
        const float v = std::max (VU_FLOOR, lv[i]);
        c.disp = v > c.disp ? v : std::max (VU_FLOOR, c.disp - VU_FALL * (float) dt);
        if (v >= c.hold) { c.hold = v; c.holdUntil = now + VU_HOLD_MS; }
        else if (now > c.holdUntil) c.hold = std::max (c.disp, c.hold - VU_FALL * (float) dt);
        if (v > c.max) c.max = v;
    }
    String key;
    for (auto& c : chans) key << roundToInt (xOf (c.disp)) << ":" << roundToInt (xOf (c.hold)) << (c.hold > 0 ? "!" : "") << "|";
    if (key != lastKey) { lastKey = key; repaint(); }
}

void VuMeter::resetMax()
{
    for (auto& c : chans) { c.max = -1000; c.hold = VU_FLOOR; }
    lastKey = {};
}

void VuMeter::paint (Graphics& g)
{
    const float left = 14, right = (float) getWidth() - 6, barH = 6;
    const float ys[2] = { 3, 13 };
    g.setFont (mono (7.5f));
    g.setColour (muted);
    g.drawText ("L", 2, (int) ys[0] - 2, 10, 10, Justification::centredLeft);
    g.drawText ("R", 2, (int) ys[1] - 2, 10, 10, Justification::centredLeft);
    ColourGradient grad (Colour (0xff15803d), xOf (-48), 0, Colour (0xffb91c1c), xOf (6), 0, false);
    const std::pair<float, uint32> stops[] = { { -18.f, 0xff22c55e }, { -9.f, 0xffa3e635 }, { -6.f, 0xfffacc15 }, { -3.f, 0xfffb923c }, { 0.f, 0xffef4444 } };
    for (auto& [db, col] : stops) grad.addColour ((xOf (db) - xOf (-48)) / (xOf (6) - xOf (-48)), Colour (col));
    for (int i = 0; i < 2; ++i)
    {
        const auto& c = chans[i];
        g.setColour (Colour (0xff171b22));
        g.fillRect (left, ys[i], right - left, barH);
        if (c.disp > VU_MIN)
        {
            g.setGradientFill (grad);
            g.fillRect (left, ys[i], std::max (0.0f, xOf (c.disp) - left), barH);
        }
        if (c.hold > VU_MIN)
        {
            g.setColour (c.hold > 0 ? Colour (0xfffecaca) : slate50);
            g.fillRect (xOf (c.hold) - 1, ys[i], 2.0f, barH);
        }
    }
    g.setColour (Colours::white.withAlpha (0.45f));
    g.fillRect ((float) roundToInt (xOf (0)), ys[0], 1.0f, ys[1] + barH - ys[0]);
    g.setColour (muted);
    for (float db : { -48.f, -24.f, -12.f, 0.f, 6.f })
    {
        const float x = jlimit (left + 5, right - 5, xOf (db));
        g.drawText (db > 0 ? "+" + String ((int) db) : String ((int) db), Rectangle<float> (x - 12, (float) getHeight() - 8, 24, 8), Justification::centred);
    }
}

// ---------------------------------------------------------------- TopBar
TopBar::TopBar (GrainBoxProcessor& p)
    : proc (p), logo (ImageCache::getFromMemory (BinaryData::ixi_logo_png, BinaryData::ixi_logo_pngSize))
{
    addAndMakeVisible (logo);
    playBtn.setTooltip ("Play / Stop (Space)");
    playBtn.setIcon (playIcon);
    playBtn.onClick = [this] { proc.model.togglePlay(); updatePlay(); };
    addAndMakeVisible (playBtn);
    voicesBadge.set (u8 ("CPU 0 % \xc2\xb7 0 grains"), Badge::Tone::neutral);
    voicesBadge.setTooltip ("Audio CPU load and grains sounding now (both spaces; at most 128 per space)");
    addAndMakeVisible (voicesBadge);
    addAndMakeVisible (vu);
    vu.setTooltip ("Master L/R meter in dBFS");
    for (auto* b : { &peakL, &peakR })
    {
        b->setTooltip ("Click to reset the peaks");
        b->onClick = [this] { vu.resetMax(); shownL = shownR = {}; updatePeakButtons(); };
        addAndMakeVisible (*b);
    }
    volLabel.setText ("Vol");
    addAndMakeVisible (volLabel);
    addAndMakeVisible (volValue);
    masterVol.setTooltip ("Master volume (-60 to +6 dB; double-click: 0 dB)");
    masterVol.setDoubleClickReturnValue (true, 0.0);
    addAndMakeVisible (masterVol);
    volAttach = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "masterVolume", masterVol);
    masterVol.onValueChange = [this] { volValue.setText (formatDb ((float) masterVol.getValue())); };
    masterVol.onValueChange();

    recBtn.setTooltip ("Record the stereo master output to ~/Music/GrainBox/grainbox_YYYY_MM_DD_HH_MM_SS.wav (24-bit)");
    recBtn.onClick = [this] { toggleRecording(); };
    helpBtn.setTooltip ("Quick help (H or ?)");
    helpBtn.onClick = [this] { if (onHelp) onHelp(); };
    setPanelButton (panelBtn, true);
    panelBtn.onClick = [this] { if (onToggleInspector) onToggleInspector(); };
    setFullScreenButton (fullBtn);
    fullBtn.onClick = [this] { if (onFullScreen) onFullScreen(); };
    for (auto* b : { &recBtn, &helpBtn, &panelBtn, &fullBtn }) addAndMakeVisible (*b);
    updatePeakButtons();
}

TopBar::~TopBar() { volAttach.reset(); }

void TopBar::setInspectorVisible (bool on) { setPanelButton (panelBtn, on); }

void TopBar::toggleRecording()
{
    if (proc.isRecording())
    {
        if (proc.stopRecording()) proc.model.notifyToast ("Recording saved to " + lastRecFile.getFullPathName());
        else proc.model.notifyToast ("Nothing was recorded.");
    }
    else
    {
        String err;
        if (! proc.startRecording (lastRecFile, err)) { proc.model.notifyToast ("Recording failed: " + err, true); return; }
        proc.model.notifyToast ("Recording to " + lastRecFile.getFileName());
    }
    tick();
}

void TopBar::updatePlay()
{
    const bool playing = proc.model.isPlaying();
    if (playing == shownPlaying) return;
    shownPlaying = playing;
    playBtn.setButtonText (playing ? "Stop" : "Play");
    playBtn.setStyle (playing ? StyledButton::stop() : StyledButton::play());
    playBtn.setIcon (playing ? stopIcon : playIcon);
}

void TopBar::updatePeakButtons()
{
    auto fmt = [] (float db) { return db <= -90 ? String::fromUTF8 ("-\xe2\x88\x9e") : String (db, 1); };
    const String l = "L " + fmt (vu.maxDb (0)), r = "R " + fmt (vu.maxDb (1));
    auto style = [] (float db) { auto s = StyledButton::normal(); if (db > 0) s.textColour = Colour (0xffdc2626); return s; };
    if (l != shownL) { shownL = l; peakL.setButtonText (l); peakL.setStyle (style (vu.maxDb (0))); }
    if (r != shownR) { shownR = r; peakR.setButtonText (r); peakR.setStyle (style (vu.maxDb (1))); }
}

void TopBar::tick()
{
    const double now = Time::getMillisecondCounterHiRes();
    const double dt = lastTick > 0 ? std::min (0.1, (now - lastTick) / 1000.0) : 0.066;
    lastTick = now;
    float l = 0, r = 0;
    proc.model.takePeaks (l, r);
    vu.update (l, r, dt);
    updatePeakButtons();

    const int v = proc.model.grainsInUse();
    const int cpu = roundToInt (100.0f * proc.cpuLoad());
    voicesBadge.set ("CPU " + String (cpu) + u8 (" % \xc2\xb7 ") + String (v) + (v == 1 ? " grain" : " grains"),
                     cpu >= 80 ? Badge::Tone::bad : v > 0 ? Badge::Tone::ok : Badge::Tone::neutral);
    updatePlay();

    if (proc.isRecording())
    {
        recBlink = ! recBlink;
        const int secs = (int) proc.recordingSeconds();
        recBtn.setButtonText ("Stop Rec " + String (secs / 60).paddedLeft ('0', 2) + ":" + String (secs % 60).paddedLeft ('0', 2));
        recBtn.showDot = true;
        recBtn.dotVisible = recBlink;
        recBtn.setStyle (StyledButton::rec());
        wasRecording = true;
    }
    else if (wasRecording)
    {
        wasRecording = false;
        recBtn.setButtonText ("Rec WAV");
        recBtn.showDot = false;
        recBtn.setStyle (StyledButton::normal());
    }
}

void TopBar::paint (Graphics& g)
{
    g.fillAll (panel);
    g.setColour (line);
    g.fillRect (0, getHeight() - 1, getWidth(), 1);
    g.setColour (fg);
    g.setFont (sans (14.0f, true));
    g.drawText ("GrainBox", 14, 0, 80, getHeight(), Justification::centredLeft);
    g.setColour (muted);
    g.setFont (sans (11.0f));
    g.drawText ("v" + String (GRAINBOX_VERSION), 88, 0, 50, getHeight(), Justification::centredLeft);
    g.setColour (Colours::white); g.fillRoundedRectangle (masterBox.toFloat(), 4.0f);
    g.setColour (line); g.drawRoundedRectangle (masterBox.toFloat().reduced (0.5f), 4.0f, 1.0f);
    if (! hintsArea.isEmpty())
    {
        g.setColour (muted);
        g.setFont (sans (11.0f));
        g.drawText (u8 ("Space Play \xc2\xb7 Drag Move boxes \xc2\xb7 Right click Menu \xc2\xb7 Tab A/B \xc2\xb7 1\xe2\x80\xa6" "0 Box \xc2\xb7 H Help"),
                    hintsArea, Justification::centredLeft, true);
    }
}

void TopBar::resized()
{
    // in a narrow window the buttons stay and the numbers go, one after the other: L/R peaks, the value of Vol, the engine badge (guide §3)
    const int fixed = 14 + 2 * (kIconButtonWidth + 8) + 52 + 8 + 128 + 8 + (124 + 22 + 76 + 4 * 6) + 8 + 78 + 8 + 130 + logo.idealWidth();
    int room = getWidth() - fixed;
    auto fits = [&room] (int w) { const bool ok = room >= w; if (ok) room -= w; else room = -1; return ok; };
    const bool withBadge = fits (118 + 6), withValue = fits (54 + 6), withPeaks = fits (2 * (66 + 6));
    voicesBadge.setVisible (withBadge);
    volValue.setVisible (withValue);
    peakL.setVisible (withPeaks);
    peakR.setVisible (withPeaks);
    auto r = getLocalBounds().reduced (14, 0).withTrimmedBottom (1);
    auto place = [&] (Component& c, int w, int ch = 26) { c.setBounds (r.removeFromRight (w).withSizeKeepingCentre (w, ch)); r.removeFromRight (8); };
    place (fullBtn, kIconButtonWidth);
    place (panelBtn, kIconButtonWidth);
    place (helpBtn, 52);
    place (recBtn, 128);
    const int mw = 124 + 22 + 76 + 4 * 6 + (withBadge ? 118 + 6 : 0) + (withValue ? 54 + 6 : 0) + (withPeaks ? 2 * (66 + 6) : 0);
    masterBox = r.removeFromRight (mw).withSizeKeepingCentre (mw, 32);
    r.removeFromRight (8);
    auto m = masterBox.reduced (6, 0);
    auto put = [&] (Component& c, int w, int ch) { c.setBounds (m.removeFromLeft (w).withSizeKeepingCentre (w, ch)); m.removeFromLeft (6); };
    if (withBadge) put (voicesBadge, 118, 16);
    put (vu, 124, 26);
    if (withPeaks) { put (peakL, 66, 20); put (peakR, 66, 20); }
    put (volLabel, 22, 20);
    put (masterVol, 76, 20);
    if (withValue) put (volValue, 54, 20);
    place (playBtn, 78);
    auto left = getLocalBounds().withTrimmedLeft (130);
    const int logoW = logo.idealWidth();
    logo.setBounds (left.removeFromLeft (logoW).withSizeKeepingCentre (logoW, LogoLink::kHeight));
    hintsArea = left.withRight (r.getRight()).withTrimmedLeft (12);
    if (hintsArea.getWidth() < 520) hintsArea = {};
}

} // namespace grainbox
