// GrainBox — the field. SPDX-License-Identifier: GPL-3.0-or-later
#include "FieldComponent.h"
#include "../ixi/look/IxiUiKit.h"

namespace grainbox
{
using namespace juce;
using namespace ixi::ui;

static constexpr int MAX_MARKS = 600;
static const Colour SEPARATOR { 0xffe2e8f0 };

FieldComponent::FieldComponent (Model& m) : model (m)
{
    model.addListener (this);
    setOpaque (true);
    setRepaintsOnMouseActivity (false);
    startTimerHz (15);
}

FieldComponent::~FieldComponent()
{
    model.removeListener (this);
    if (drag == Drag::Boxes) model.endBoxDrag();
}

// ---------------------------------------------------------------- geometry
Rectangle<float> FieldComponent::halfBounds (int space) const
{
    const float W = (float) getWidth(), H = (float) getHeight();
    const float w2 = std::floor ((W - 1.0f) * 0.5f);
    return space == 0 ? Rectangle<float> (0, 0, w2, H) : Rectangle<float> (w2 + 1.0f, 0, W - w2 - 1.0f, H);
}

int FieldComponent::spaceAt (Point<float> px) const { return px.x < halfBounds (1).getX() ? 0 : 1; }

Point<float> FieldComponent::toPx (int space, Point<float> n) const
{
    const auto r = halfBounds (space).reduced (BOX_PX * 0.5f);
    return { r.getX() + n.x * r.getWidth(), r.getY() + (1.0f - n.y) * r.getHeight() };
}

Point<float> FieldComponent::toNorm (int space, Point<float> px) const
{
    const auto r = halfBounds (space).reduced (BOX_PX * 0.5f);
    return { (px.x - r.getX()) / std::max (1.0f, r.getWidth()), 1.0f - (px.y - r.getY()) / std::max (1.0f, r.getHeight()) };
}

int FieldComponent::boxAt (Point<float> px) const
{
    const float half = BOX_PX * 0.5f + 2.0f;   // a little margin: the boxes are small
    auto hit = [&] (int key) { const auto c = boxCentre (key); return std::abs (px.x - c.x) <= half && std::abs (px.y - c.y) <= half; };
    // the drawing order, from the top: selected boxes, then the others (last drawn first)
    for (auto it = model.selected.rbegin(); it != model.selected.rend(); ++it) if (hit (*it)) return *it;
    const int s = spaceAt (px);
    for (int b = NUM_BOXES - 1; b >= 0; --b)
        if (! model.selected.count (boxKey (s, b)) && hit (boxKey (s, b))) return boxKey (s, b);
    return -1;
}

String FieldComponent::boxText (int key) const
{
    const int s = keySpace (key), b = keyBox (key);
    String t = String (kSpaceNames[s]) + " " + kBoxes[b].name;
    for (bool y : { false, true })
    {
        const auto a = model.axisText (s, b, y);
        if (a.isNotEmpty()) t << u8 (" \xc2\xb7 ") << a.replace ("  ", " ");
    }
    return t;
}

Colour FieldComponent::ink (int space) const
{
    return model.isSpaceDark (space) ? Colours::white : slate700;
}

// ---------------------------------------------------------------- timer and grain marks
void FieldComponent::tickMarks()
{
    const double now = Time::getMillisecondCounterHiRes() * 0.001;
    GrainEvent e;
    while (model.popGrainEvent (e))
        if (model.grainMarks && (int) marks.size() < MAX_MARKS && e.space < NUM_SPACES)
            marks.push_back ({ (int) e.space, e.pos, e.dur, e.amp, now });
    marks.erase (std::remove_if (marks.begin(), marks.end(), [now] (const Mark& m) { return now - m.t0 > m.dur; }), marks.end());
    if (! model.grainMarks) marks.clear();
}

void FieldComponent::timerCallback()
{
    // a drag whose mouse-up was lost (focus change...) must not stay on
    if (drag != Drag::None && ! ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown()) endDrag();
    if (drag == Drag::Copy && moved) updateCopy (copyPos, ModifierKeys::getCurrentModifiersRealtime().isShiftDown());   // also with the pointer still
    tickMarks();
    repaint();
}

// ---------------------------------------------------------------- painting
void FieldComponent::paintGuides (Graphics& g)
{
    // one cached layer: colour, image, guides (guide §3), at the display's scale
    const float scale = std::max (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    String key;
    key << getWidth() << "x" << getHeight() << "@" << scale << "|" << (int) model.guidesVisible << "|" << model.activeSpace << "|" << (int) model.isLoading();
    for (int s = 0; s < NUM_SPACES; ++s)
    {
        const auto [cs, ce] = model.region (s);
        key << "|" << model.spaceSampleId[(size_t) s] << ":" << model.spaceSampleName (s) << ":" << cs << ":" << ce << ":" << (int) model.isSpaceOn (s)
            << ":" << model.background[(size_t) s].toString() << ":" << (int) model.pitchGrid (s) << ":" << model.scaleIndex (s);
        const auto& im = model.images[(size_t) s];
        key << ":" << im.id << ":" << (int) im.valid() << ":" << im.amount << ":" << (int) im.crop;
    }
    if (! guides.isValid() || key != guidesKey)
    {
        guidesKey = key;
        guidesScale = scale;
        guides = Image (Image::RGB, std::max (1, roundToInt (getWidth() * scale)), std::max (1, roundToInt (getHeight() * scale)), false);
        Graphics gg (guides);
        gg.addTransform (AffineTransform::scale (scale));
        for (int s = 0; s < NUM_SPACES; ++s)
        {
            const auto half = halfBounds (s);
            gg.setColour (model.background[(size_t) s]);
            gg.fillRect (half);
            // the space's image over its colour, mixed by Amount; Stretch keeps each box on the same point of it
            const auto& im = model.images[(size_t) s];
            if (im.valid())
            {
                Graphics::ScopedSaveState ss (gg);
                gg.reduceClipRegion (half.toNearestInt());
                ixi::BackImage::draw (gg, half, im.image, im.amount, im.crop, scaledImage[s]);
            }
            else scaledImage[s] = {};   // removed: do not keep its memory
            paintHalfGuides (gg, s);
        }
        gg.setColour (SEPARATOR);
        gg.fillRect (halfBounds (0).getRight(), 0.0f, 1.0f, (float) getHeight());
    }
    if (guidesScale > 1.0f) g.drawImageTransformed (guides, AffineTransform::scale (1.0f / guidesScale));
    else g.drawImageAt (guides, 0, 0);
}

void FieldComponent::paintHalfGuides (Graphics& g, int s)
{
    const auto half = halfBounds (s);
    const auto inner = half.reduced (BOX_PX * 0.5f, 0);
    const auto* item = model.spaceSample (s);
    const Colour col = ink (s);
    if (model.guidesVisible)
    {
        // the waveform of the region, under the Blue box's range (left = start of the region, right = its end)
        if (item != nullptr && ! item->peaks.empty())
        {
            const auto [cs, ce] = model.region (s);
            const int n = (int) item->peaks.size();
            const float cy = half.getCentreY(), hh = half.getHeight() * 0.42f;
            g.setColour (model.isSpaceDark (s) ? Colours::white.withAlpha (0.14f) : slate900.withAlpha (0.09f));
            const int x0 = (int) std::floor (inner.getX()), x1 = (int) std::ceil (inner.getRight());
            for (int x = x0; x < x1; ++x)
            {
                const float t0 = cs + (ce - cs) * ((float) x - inner.getX()) / inner.getWidth();
                const float t1 = cs + (ce - cs) * ((float) x + 1.0f - inner.getX()) / inner.getWidth();
                int i0 = jlimit (0, n - 1, (int) (t0 * (float) n)), i1 = jlimit (i0, n - 1, (int) (t1 * (float) n));
                float a = 0;
                for (int i = i0; i <= i1; ++i) a = std::max (a, item->peaks[(size_t) i]);
                const float h = std::max (1.0f, a * hh);
                g.fillRect ((float) x, cy - h, 1.0f, 2.0f * h);
            }
        }
        paintGrid (g, s);   // over the faint waveform
        // "A · name" at the top left; the active space's letter in blue
        g.setFont (sans (12.0f));
        const String letter = kSpaceNames[s];
        const float lw = textWidth (sans (12.0f, true), letter);
        g.setColour (s == model.activeSpace ? blue : col.withAlpha (0.8f));
        g.setFont (sans (12.0f, true));
        g.drawText (letter, Rectangle<float> (half.getX() + 10, 8, lw + 2, 16), Justification::centredLeft);
        g.setFont (sans (12.0f));
        g.setColour (col.withAlpha (0.7f));
        String name = model.spaceSampleName (s);
        if (name.isEmpty()) name = model.isLoading() ? String (u8 ("loading\xe2\x80\xa6")) : String ("no sound");
        g.drawText (u8 ("\xc2\xb7 ") + name, Rectangle<float> (half.getX() + 14 + lw, 8, half.getWidth() - lw - 24, 16),
                    Justification::centredLeft, true);
        if (item == nullptr && ! model.isLoading())
        {
            g.setColour (col.withAlpha (0.6f));
            g.setFont (sans (13.0f));
            g.drawFittedText ("Drop a sound here or use Load Sample(s)", half.reduced (24).toNearestInt(), Justification::centred, 2);
        }
    }
    else if (s == model.activeSpace)
    {
        g.setColour (blue);   // the active space is shown even without guides: a thin line on top
        g.fillRect (half.getX(), 0.0f, half.getWidth(), 2.0f);
    }
    if (! model.isSpaceOn (s))
    {
        g.setColour (slate400.withAlpha (0.28f));
        g.fillRect (half);
        g.setColour (col.withAlpha (0.8f));
        g.setFont (sans (16.0f, true));
        g.drawText ("Off", half.withHeight (half.getHeight() * 0.5f).withY (half.getCentreY() + 20).toNearestInt(),
                    Justification::centredTop);
    }
}

void FieldComponent::paintGrid (Graphics& g, int s)
{
    // the pitch grid of the space on the Red box's rate axis (decision 23; drawn as Lauki's): Cents = paintCents,
    // Scale / Harmonic = solid lines where the Red box lands and the grains sound; the root and
    // its octaves (h1, h2, h4...) stronger. Mirrored below the middle (backwards), labels on the left (st) or right (h).
    const auto grid = model.pitchGrid (s);
    if (grid == ixi::PitchGrid::Off) return;
    const auto half = halfBounds (s);
    const bool dark = model.isSpaceDark (s);
    if (grid == ixi::PitchGrid::Cents) { paintCents (g, s, dark); return; }
    const Colour lineCol = dark ? Colours::white : Colour (0xff475569);
    float lastY[2] = { 1e9f, -1e9f };            // last line drawn above / below the middle (lines closer than 3 px are left out)
    float lastLabel[2] = { 1e9f, -1e9f };
    int k = 0;
    g.setFont (mono (9.0f));
    forEachGridRate (grid, model.scaleIndex (s), [&] (double rate, bool strong)
    {
        ++k;
        for (int side = 0; side < 2; ++side)
        {
            const float y = std::round (toPx (s, { 0.0f, unmapParam (Rate, (float) (side == 0 ? rate : -rate)) }).y);
            const float gap = std::abs (y - lastY[side]);
            if (gap < 3.0f && ! strong) continue;
            lastY[side] = y;
            g.setColour (lineCol.withAlpha (strong ? (dark ? 0.45f : 0.70f) : (dark ? 0.22f : 0.38f)));
            g.fillRect (half.getX(), y, half.getWidth(), 1.0f);
            if (! strong || y < half.getY() + 30 || y > half.getBottom() - 8 || std::abs (y - lastLabel[side]) < 12) continue;
            lastLabel[side] = y;
            g.setColour (dark ? Colours::white.withAlpha (0.7f) : muted);
            if (grid == ixi::PitchGrid::Harmonic)
                g.drawText ("h" + String (k), Rectangle<float> (half.getRight() - 48, y - 12, 40, 11), Justification::bottomRight);
            else
            {
                const int st = (int) std::lround (semitonesOfRate (rate));
                g.drawText ((st > 0 ? "+" : "") + String (st) + (st == 0 ? " st" : ""), Rectangle<float> (half.getX() + 6, y - 12, 48, 11),
                            Justification::bottomLeft);
            }
        }
    });
}

void FieldComponent::paintCents (Graphics& g, int s, bool dark)
{
    // Cents (as Lauki's ruler, on the rate axis): a dashed line on every semitone (octaves stronger), the ruler of
    // ticks on the left at the marks the Red box lands on (10 or 50 cents, centsStepAt, as Model::snapBoxY) — semitones long, half semitones middle, cents short — and the semitone labels,
    // every 1, 2, 3, 6 or 12 semitones as the room allows in each octave. Mirrored below the middle (backwards).
    // Ticks or lines too close to the last one are left out (they crowd towards the middle, where rate 1/8 is).
    const auto half = halfBounds (s);
    const auto r = half.reduced (BOX_PX * 0.5f);
    const double pxPerRate = r.getHeight() / (double) (kParamSpecs[Rate].max - kParamSpecs[Rate].min);
    const Colour dashCol = dark ? Colours::white : Colour (0xff94a3b8);
    const Colour tickSemi = dark ? Colours::white.withAlpha (0.6f) : Colour (0xff94a3b8),
                 tickFine = dark ? Colours::white.withAlpha (0.35f) : Colour (0xffcbd5e1);
    const float dashes[] = { 3.0f, 3.0f };
    auto yOf = [&] (double rate, int side) { return std::round (toPx (s, { 0.0f, unmapParam (Rate, (float) (side == 0 ? rate : -rate)) }).y); };
    const int lo = (int) RATE_GRID_LO_ST * 100, hi = (int) RATE_GRID_HI_ST * 100;

    // semitone lines, from the top down (the room is widest at high rates)
    float lastLine[2] = { -1e9f, 1e9f };
    for (int c = hi; c >= lo; c -= 100)
        for (int side = 0; side < 2; ++side)
        {
            const float y = yOf (rateOfSemitones (c / 100.0), side);
            const bool octave = (c / 100) % 12 == 0;
            if (std::abs (y - lastLine[side]) < 3.0f && ! octave) continue;
            lastLine[side] = y;
            g.setColour (dashCol.withAlpha (c == 0 ? 0.55f : octave ? 0.45f : 0.30f));
            g.drawDashedLine (Line<float> (half.getX(), y + 0.5f, half.getRight(), y + 0.5f), dashes, 2, 1.0f);
        }

    // the ruler of ticks
    float lastTick[2] = { -1e9f, 1e9f };
    for (int c = hi; c >= lo; c -= 10)
    {
        const double rate = rateOfSemitones (c / 100.0);
        const bool semi = c % 100 == 0, halfT = c % 50 == 0;
        if (! halfT && centsStepAt (rate, pxPerRate) != 10) continue;   // 50-cent marks there (as the snapping)
        const float tw = semi ? 11.0f : halfT ? 7.0f : 4.0f, th = semi ? 1.5f : 1.0f;
        for (int side = 0; side < 2; ++side)
        {
            const float y = yOf (rate, side);
            if (std::abs (y - lastTick[side]) < 3.0f) continue;
            lastTick[side] = y;
            g.setColour (semi ? tickSemi : tickFine);
            g.fillRect (half.getX(), y - th / 2, tw, th);
        }
    }

    // semitone labels: per octave, every 1, 2, 3, 6 or 12 semitones, the smallest step at least 14 px tall at the
    // octave's lowest pitch (so the labels are regular inside an octave)
    g.setFont (mono (9.0f));
    g.setColour (dark ? Colours::white.withAlpha (0.7f) : muted);
    float lastLabel[2] = { -1e9f, 1e9f };
    for (int st = (int) RATE_GRID_HI_ST; st >= (int) RATE_GRID_LO_ST; --st)
    {
        const double rate = rateOfSemitones ((double) st);
        const int octaveLow = (int) std::floor (st / 12.0) * 12;
        const double pxSt = rateOfSemitones ((double) octaveLow) * (std::exp2 (1.0 / 12.0) - 1.0) * pxPerRate;
        int every = 0;
        for (int k : { 1, 2, 3, 6, 12 }) if (pxSt * k >= 14.0) { every = k; break; }
        if (every == 0 || st % every != 0) continue;
        for (int side = 0; side < 2; ++side)
        {
            const float y = yOf (rate, side);
            if (y < half.getY() + 30 || y > half.getBottom() - 10 || std::abs (y - lastLabel[side]) < 12.0f) continue;
            lastLabel[side] = y;
            g.drawText ((st > 0 ? "+" : "") + String (st) + (st == 0 ? " st" : ""),
                        Rectangle<float> (half.getX() + 16, y - 7, 48, 14), Justification::centredLeft);
        }
    }
}

void FieldComponent::paintMarks (Graphics& g)
{
    if (! model.grainMarks || marks.empty()) return;
    const double now = Time::getMillisecondCounterHiRes() * 0.001;
    const Colour c = boxColour (4).withAlpha (1.0f);   // the Blue box's colour
    for (const auto& m : marks)
    {
        const float p = (float) jlimit (0.0, 1.0, (now - m.t0) / std::max (0.001f, m.dur));
        const float env = std::pow (std::sin (MathConstants<float>::pi * p), 2.0f);
        const float alpha = jlimit (0.0f, 0.9f, env * (0.25f + m.amp));
        if (alpha < 0.02f) continue;
        const auto half = halfBounds (m.space);
        const float x = toPx (m.space, { m.pos, 0.0f }).x;
        g.setColour (c.withAlpha (alpha));
        g.fillRect (std::round (x), half.getY() + half.getHeight() * 0.2f, 1.0f, half.getHeight() * 0.6f);
    }
}

void FieldComponent::paintConnections (Graphics& g, int s)
{
    const float dashes[] = { 2.0f, 3.0f };
    g.setColour (ink (s).withAlpha (0.45f));
    for (const auto& c : kConnections)
    {
        Path line, dotted;
        line.startNewSubPath (boxCentre (boxKey (s, c[0])));
        line.lineTo (boxCentre (boxKey (s, c[1])));
        PathStrokeType (1.0f).createDashedStroke (dotted, line, dashes, 2);
        g.fillPath (dotted);
    }
}

void FieldComponent::paintBox (Graphics& g, int key)
{
    const auto c = boxCentre (key);
    const auto r = Rectangle<float> (BOX_PX, BOX_PX).withCentre (c).toNearestInt().toFloat();
    const auto col = boxColour (keyBox (key));
    g.setColour (col);
    g.fillRect (r);
    g.setColour (col.withAlpha (1.0f).darker (0.5f).withAlpha (std::max (0.6f, col.getFloatAlpha())));
    g.drawRect (r, 1.0f);
    if (model.selected.count (key))
    {
        // the guide's selection mark (§3): blue 1 px frame 3 px out, a white line inside it
        g.setColour (blue);
        g.drawRect (r.expanded (3.0f), 1.0f);
        g.setColour (Colours::white);
        g.drawRect (r.expanded (2.0f), 1.0f);
    }
}

void FieldComponent::paintDragLabel (Graphics& g)
{
    if (drag != Drag::Boxes || ! moved || grabbedKey < 0) return;
    paintLabel (g, boxText (grabbedKey), boxCentre (grabbedKey));
}

void FieldComponent::paintLabel (Graphics& g, const String& t, Point<float> c) const
{
    const auto f = sans (11.0f);
    const float w = textWidth (f, t) + 14, h = 18;
    auto r = Rectangle<float> (c.x + 14, c.y - h - 10, w, h);
    const auto area = getLocalBounds().toFloat().reduced (4);
    if (r.getRight() > area.getRight()) r.setX (c.x - 14 - w);
    r = r.constrainedWithin (area);
    g.setColour (Colours::white.withAlpha (0.94f));
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (line);
    g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
    g.setColour (slate700);
    g.setFont (f);
    g.drawText (t, r, Justification::centred, false);
}

void FieldComponent::paint (Graphics& g)
{
    paintGuides (g);
    paintMarks (g);
    for (int s = 0; s < NUM_SPACES; ++s)
    {
        paintConnections (g, s);
        for (int b = 0; b < NUM_BOXES; ++b) if (! model.selected.count (boxKey (s, b))) paintBox (g, boxKey (s, b));
    }
    for (int k : model.selected) paintBox (g, k);   // selected boxes on top
    if (drag == Drag::Frame && ! frame.isEmpty())
    {
        Path rect, dashed;
        rect.addRectangle (frame);
        const float dashes[] = { 4.0f, 3.0f };
        PathStrokeType (1.0f).createDashedStroke (dashed, rect, dashes, 2);
        g.setColour (blue.withAlpha (0.07f));
        g.fillRect (frame);
        g.setColour (blue);
        g.fillPath (dashed);
    }
    paintDragLabel (g);
    paintCopy (g);
}

// ---------------------------------------------------------------- mouse
void FieldComponent::endDrag()
{
    if (drag == Drag::Boxes && moved) model.endBoxDrag();
    drag = Drag::None;
    frame = {};
    dragFrom.clear();
    grabbedKey = -1;
    setMouseCursor (hoverKey >= 0 ? MouseCursor::DraggingHandCursor : MouseCursor::NormalCursor);
    startTimerHz (15);
    repaint();
}

bool FieldComponent::cancelDrag()
{
    if (drag == Drag::None) return false;
    if (drag == Drag::Boxes && moved) model.moveBoxes (dragFrom);   // inside the drag's gesture
    if (drag == Drag::Frame) model.setSelection (selectedBefore);
    clickedInGroup = false;
    endDrag();   // the button may still be down: the rest of the drag does nothing
    return true;
}

void FieldComponent::mouseDown (const MouseEvent& e)
{
    if (drag != Drag::None) endDrag();
    selectedBefore = model.selected;
    const auto pos = e.position;
    const auto mods = e.mods;
    const int space = spaceAt (pos);

    if (mods.isPopupMenu())
    {
        // right button: a click opens the menu of that half (at mouse up), a drag copies it to the other one (decision 37)
        lastDownEmpty = false;
        drag = Drag::Copy;
        moved = false;
        copyFrom = space;
        copyAll = false;
        dragStart = copyPos = pos;
        startTimerHz (60);
        return;
    }

    const bool adds = mods.isShiftDown() || mods.isCommandDown() || mods.isCtrlDown();
    const int key = boxAt (pos);
    prevDownEmpty = lastDownEmpty;
    lastDownEmpty = key < 0 && ! adds;
    if (key >= 0)
    {
        if (adds)
        {
            model.toggleSelected (key);
            if (! model.selected.count (key)) return;
        }
        else if (! model.selected.count (key)) model.selectOnly (key);
        else model.setActiveSpace (keySpace (key));
        clickedInGroup = model.selected.size() > 1 && ! adds;
        drag = Drag::Boxes;
        moved = false;
        grabbedKey = key;
        dragStart = pos;
        dragFrom.clear();
        for (int k : model.selected) dragFrom.push_back ({ k, model.boxPos (keySpace (k), keyBox (k)) });
        setMouseCursor (MouseCursor::DraggingHandCursor);
        startTimerHz (60);
        return;
    }

    model.setActiveSpace (space);
    frameAdds = adds;
    frameBase = adds ? model.selected : std::set<int> {};
    if (! adds) model.clearSelection();
    drag = Drag::Frame;
    dragStart = pos;
    frame = {};
    startTimerHz (60);
}

std::vector<std::pair<int, Point<float>>> FieldComponent::draggedPositions (Point<float> delta) const
{
    // each box moves by the same pixels and stays inside its own half (clamped box by box, DESIGN §2)
    std::vector<std::pair<int, Point<float>>> pos;
    for (auto& [key, from] : dragFrom)
    {
        const auto r = halfBounds (keySpace (key)).reduced (BOX_PX * 0.5f);
        const float dx = delta.x / std::max (1.0f, r.getWidth()), dy = -delta.y / std::max (1.0f, r.getHeight());
        const float y = model.snapBoxY (keySpace (key), keyBox (key), jlimit (0.0f, 1.0f, from.y + dy), r.getHeight());   // pitch grid
        pos.push_back ({ key, { jlimit (0.0f, 1.0f, from.x + dx), y } });
    }
    return pos;
}

void FieldComponent::mouseDrag (const MouseEvent& e)
{
    // (a lost mouse-up is caught by the timer)
    if (drag == Drag::Boxes)
    {
        if (! moved && e.position.getDistanceFrom (dragStart) < 2.0f) return;
        if (! moved)
        {
            std::set<int> keys;
            for (auto& [k, p] : dragFrom) keys.insert (k);
            model.beginBoxDrag (keys);
            moved = true;
        }
        model.moveBoxes (draggedPositions (e.position - dragStart));
    }
    else if (drag == Drag::Copy)
    {
        if (! moved && e.position.getDistanceFrom (dragStart) < COPY_DRAG_PX) return;
        if (! moved) setMouseCursor (MouseCursor::CopyingCursor);
        moved = true;
        updateCopy (e.position, e.mods.isShiftDown());
    }
    else if (drag == Drag::Frame)
    {
        frame = Rectangle<float> (dragStart, e.position);
        std::set<int> keys = frameBase;
        const float half = BOX_PX * 0.5f;
        for (int k = 0; k < NUM_SPACES * NUM_BOXES; ++k)
        {
            const auto c = boxCentre (k);
            if (frame.intersects (Rectangle<float> (c.x - half, c.y - half, 2 * half, 2 * half))) keys.insert (k);
        }
        model.setSelection (keys);
        repaint();
    }
}

void FieldComponent::mouseUp (const MouseEvent& e)
{
    if (drag == Drag::Copy)
    {
        const bool click = ! moved && e.position.getDistanceFrom (dragStart) < COPY_DRAG_PX;
        if (! click) updateCopy (e.position, copyAll);   // Shift: what the label says
        const int from = copyFrom, to = 1 - copyFrom;
        const String what = copyLabel();
        endDrag();
        if (click)
        {
            model.setActiveSpace (from);
            SafePointer<FieldComponent> safe (this);
            auto menu = spaceMenu (from);
            menu.setLookAndFeel (&getLookAndFeel());
            menu.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withMousePosition(),
                                [safe, from] (int r) { if (safe != nullptr) safe->spaceMenuChosen (from, r); });
        }
        else if (what.isNotEmpty()) model.copySpace (from, to, what == "copy all");
        return;
    }
    // a click (no drag) on a box of a group selects only it
    const int key = grabbedKey;
    const bool selectIt = drag == Drag::Boxes && ! moved && clickedInGroup;
    clickedInGroup = false;
    if (drag != Drag::None) endDrag();
    if (selectIt) model.selectOnly (key);
}

void FieldComponent::mouseDoubleClick (const MouseEvent& e)
{
    // on the background only: on a box it would be too easy to silence a space by mistake
    if (e.getNumberOfClicks() == 2 && prevDownEmpty && lastDownEmpty && ! e.mods.isPopupMenu()) toggleSpace (spaceAt (e.position));
}

void FieldComponent::toggleSpace (int space)
{
    model.toggleSpaceOn (space);
    model.notifyToast ("Space " + String (kSpaceNames[space]) + (model.isSpaceOn (space) ? " on." : " off."));
}

// ---------------------------------------------------------------- right button: menu and copy (guide §3, decision 37)
PopupMenu FieldComponent::spaceMenu (int space) const
{
    const String other = String (" to space ") + kSpaceNames[1 - space];
    PopupMenu m, sound;
    m.addSectionHeader ("Space " + String (kSpaceNames[space]));
    m.addItem (mOnOff, model.isSpaceOn (space) ? "turn off" : "turn on");
    m.addItem (mImport, u8 ("import sound\xe2\x80\xa6"));
    for (size_t i = 0; i < model.library.size(); ++i)
        sound.addItem (mSound + (int) i, model.library[i]->name, true, model.library[i]->id == model.spaceSampleId[(size_t) space]);
    m.addSubMenu ("sound", sound, ! model.library.empty());
    m.addItem (mCopySound, "copy sound" + other, model.hasSound (space));
    m.addItem (mCopyAll, "copy all" + other);
    m.addSeparator();
    if (model.isPlaying()) m.addItem (mStop, "stop"); else m.addItem (mPlay, "play");
    return m;
}

void FieldComponent::spaceMenuChosen (int space, int item)
{
    switch (item)
    {
        case 0: break;
        case mOnOff: toggleSpace (space); break;
        case mImport: if (onImportSound) onImportSound (space); break;
        case mCopySound: model.copySpace (space, 1 - space, false); break;
        case mCopyAll: model.copySpace (space, 1 - space, true); break;
        // what the menu said, also if the host started or stopped it meanwhile
        case mPlay: if (! model.isPlaying()) model.setPlaying (true); break;
        case mStop: if (model.isPlaying()) model.setPlaying (false); break;
        default:
            if (item >= mSound && item < mSound + (int) model.library.size())
                model.setSpaceSample (space, model.library[(size_t) (item - mSound)]->id);
            break;
    }
}

String FieldComponent::copyLabel() const
{
    if (drag != Drag::Copy || ! moved || ! getLocalBounds().toFloat().contains (copyPos) || spaceAt (copyPos) == copyFrom) return {};
    return copyAll || ! model.hasSound (copyFrom) ? "copy all" : "copy sound";
}

void FieldComponent::updateCopy (Point<float> pos, bool shift)
{
    if (pos == copyPos && shift == copyAll) return;
    copyPos = pos;
    copyAll = shift;
    repaint();
}

void FieldComponent::paintCopy (Graphics& g)
{
    if (drag != Drag::Copy || ! moved) return;
    const String text = copyLabel();
    if (text.isNotEmpty())   // the half that will get it
    {
        const auto half = halfBounds (1 - copyFrom);
        g.setColour (blue.withAlpha (0.07f));
        g.fillRect (half);
        g.setColour (blue);
        g.drawRect (half, 2.0f);
    }
    Path path, dotted;
    path.startNewSubPath (dragStart);
    path.lineTo (copyPos);
    const float dashes[] = { 2.0f, 3.0f };
    PathStrokeType (1.5f).createDashedStroke (dotted, path, dashes, 2);
    g.setColour (blue);
    g.fillPath (dotted);
    g.fillEllipse (Rectangle<float> (5, 5).withCentre (dragStart));
    if (text.isNotEmpty()) paintLabel (g, text, copyPos);
}

void FieldComponent::mouseMove (const MouseEvent& e)
{
    hoverKey = boxAt (e.position);
    if (drag == Drag::None) setMouseCursor (hoverKey >= 0 ? MouseCursor::DraggingHandCursor : MouseCursor::NormalCursor);
}

String FieldComponent::getTooltip()
{
    if (drag != Drag::None || hoverKey < 0) return {};
    return boxText (hoverKey);
}

} // namespace grainbox
