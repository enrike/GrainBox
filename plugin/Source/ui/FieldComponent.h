// GrainBox — the field: two halves, A (left) and B (right), each with its background, the waveform of its region,
// its grain marks, the dotted connections and its 10 boxes; selection and the mouse (docs/DESIGN.md §2, §5).
// A box's position is normalised 0..1 in its own half (y up); its centre keeps half a box from the edges.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <JuceHeader.h>
#include "../Model.h"

namespace grainbox
{

class FieldComponent : public juce::Component,
                       public juce::TooltipClient,
                       private Model::Listener,
                       private juce::Timer
{
public:
    explicit FieldComponent (Model&);
    ~FieldComponent() override;

    static constexpr float BOX_PX = 14.0f;
    static constexpr float COPY_DRAG_PX = 4.0f;             // right button: less is a click (the menu)

    std::function<void (int space)> onImportSound;

    // the right-click menu of a half (guide §3, decision 37; also used by the tests)
    enum MenuItem { mOnOff = 1, mImport, mCopySound, mCopyAll, mPlay, mStop, mSound = 100 };
    juce::PopupMenu spaceMenu (int space) const;
    void spaceMenuChosen (int space, int item);
    juce::String copyLabel() const;                         // "copy sound" / "copy all"; empty = nothing would be copied

    // geometry (also used by the tests)
    juce::Rectangle<float> halfBounds (int space) const;
    int spaceAt (juce::Point<float> px) const;
    juce::Point<float> toPx (int space, juce::Point<float> norm) const;
    juce::Point<float> toNorm (int space, juce::Point<float> px) const;   // not clamped
    juce::Point<float> boxCentre (int key) const { return toPx (keySpace (key), model.boxPos (keySpace (key), keyBox (key))); }
    int boxAt (juce::Point<float> px) const;               // key, -1 = none (the top one)
    std::vector<std::pair<int, juce::Point<float>>> draggedPositions (juce::Point<float> deltaPx) const;
    juce::String boxText (int key) const;                  // "Orange · Grain duration 0.110 s · Trigger rate 7.75 /s"
    int numMarks() const { return (int) marks.size(); }

    void paint (juce::Graphics&) override;
    void resized() override { invalidateGuides(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hoverKey = -1; }
    juce::String getTooltip() override;

    void invalidateGuides() { guides = {}; repaint(); }
    bool cancelDrag();                                      // Esc: the boxes, or the selection, as before it; false = no drag
    void tickMarks();                                       // drains the grain events (timer; tests)

private:
    void timerCallback() override;
    void boxesChanged() override { repaint(); }
    void selectionChanged() override { invalidateGuides(); }
    void spacesChanged() override { invalidateGuides(); }
    void settingsChanged() override { invalidateGuides(); }
    void libraryChanged() override { invalidateGuides(); }

    void paintGuides (juce::Graphics&);
    void paintHalfGuides (juce::Graphics&, int space);
    void paintMarks (juce::Graphics&);
    void paintConnections (juce::Graphics&, int space);
    void paintBox (juce::Graphics&, int key);
    void paintDragLabel (juce::Graphics&);
    void paintLabel (juce::Graphics&, const juce::String&, juce::Point<float> at) const;
    void endDrag();
    void toggleSpace (int space);
    void paintCopy (juce::Graphics&);
    void updateCopy (juce::Point<float> pos, bool shift);
    void paintGrid (juce::Graphics&, int space);
    void paintCents (juce::Graphics&, int space, bool darkBackground);
    juce::Colour ink (int space) const;     // text and lines: dark on light backgrounds, white on dark ones

    Model& model;
    juce::Image guides;
    ixi::BackImage::Scaled scaledImage[NUM_SPACES];   // each space's image at the size of its half
    float guidesScale = 1.0f;   // the layer is drawn at the display's scale
    juce::String guidesKey;

    struct Mark { int space; float pos, dur, amp; double t0; };
    std::vector<Mark> marks;

    enum class Drag { None, Boxes, Frame, Copy } drag = Drag::None;
    int grabbedKey = -1, hoverKey = -1;
    juce::Point<float> dragStart;
    std::vector<std::pair<int, juce::Point<float>>> dragFrom;   // key -> normalised position at mouse down
    juce::Rectangle<float> frame;
    bool frameAdds = false, moved = false, clickedInGroup = false;
    // the right button: from a half, pressed at dragStart (moved: it is a drag, not a click)
    int copyFrom = 0;
    bool copyAll = false;
    juce::Point<float> copyPos;
    bool lastDownEmpty = false, prevDownEmpty = false;      // a double-click counts only if both clicks were on the background
    std::set<int> frameBase, selectedBefore;                // selectedBefore: at mouse down

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FieldComponent)
};

} // namespace grainbox
