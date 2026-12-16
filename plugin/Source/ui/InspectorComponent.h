// GrainBox — right panel in cards: SPACE, BOX, SAMPLING, SETTINGS & SESSIONS (docs/DESIGN.md §5).
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <JuceHeader.h>
#include "../Model.h"
#include "../ixi/look/IxiUiKit.h"
#include "../ixi/session/SessionRow.h"

namespace grainbox
{

/** N equal segments, one selected (the active space A | B); the look of ixi::ui::SegmentedToggle (from StockSynth). */
class ChoiceToggle : public juce::Component, public juce::SettableTooltipClient
{
public:
    ChoiceToggle (juce::StringArray labelsToUse, juce::Colour selectedColour)
        : labels (std::move (labelsToUse)), col (selectedColour)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }
    void setSelected (int i) { if (i != selected) { selected = i; repaint(); } }
    int getSelected() const { return selected; }
    std::function<void (int)> onChange;

    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& e) override;
    juce::Rectangle<int> segment (int i) const;

private:
    juce::StringArray labels;
    juce::Colour col;
    int selected = 0;
};

/** Region (Start / Len) of the active space's sound (ixi-juce-guide §3, from Slicer). */
class RegionComponent : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit RegionComponent (Model& m) : model (m)
    {
        setTooltip ("Drag the handles to set start / end; drag between handles to shift both; double-click between handles to reset");
    }
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hoverBand = false; repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    static constexpr float kThumbW = 13.0f;
    float valueToX (float v) const { return v * ((float) getWidth() - kThumbW) + kThumbW * 0.5f; }
    float xToValue (float x) const { return (x - kThumbW * 0.5f) / std::max (1.0f, (float) getWidth() - kThumbW); }

private:
    enum class Drag { none, start, end, band };
    Drag hitTestDrag (juce::Point<float>) const;
    void gesture (bool begin);

    Model& model;
    Drag drag = Drag::none;
    int dragSpace = 0;
    float dragStartX = 0, origStart = 0, span = 1;
    bool hoverBand = false;
};

/** SAMPLING card meter: the chosen source (one bar if mono) with the Start at level (from Lauki). */
class RecMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    void update (float peakL, float peakR, bool stereo, float thresholdDb, double dtSec);
    void paint (juce::Graphics&) override;
private:
    struct Ch { float disp = -90, hold = -90; double holdUntil = 0; };
    Ch chans[2];
    bool stereo = true;
    float threshold = -61;
    juce::String lastKey;
    float xOf (float db) const;
};

/** One entry of the BOX card's legend: swatch + key + name; a click selects that box in the active space. */
class LegendItem : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit LegendItem (int boxIndex);
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent& e) override { if (onClick && contains (e.getPosition())) onClick(); }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void setSelected (bool s) { if (s != selected) { selected = s; repaint(); } }
    std::function<void()> onClick;
private:
    int box;
    bool selected = false;
};

class InspectorContent : public juce::Component, private Model::Listener
{
public:
    InspectorContent (Model&, juce::AudioProcessorValueTreeState&);
    ~InspectorContent() override;
    void tick();                       // ~15 Hz
    void syncFromModel();
    int idealHeight() const { return contentHeight; }
    std::function<void()> onToggleGuides, onLoadSamples, onSaveSession, onImportSession;

    void paint (juce::Graphics&) override;
    void resized() override;

    // for the tests
    ixi::SessionRow sessionRow { "GrainBox" };
    juce::ComboBox sampleBox;
    ChoiceToggle spaceSeg { { "A", "B" }, ixi::ui::slate800 };
    RegionComponent region;
    std::vector<std::unique_ptr<LegendItem>> legend;
    ixi::ui::SegmentedToggle& onToggle() { return onRow.seg; }
    juce::String boxSummary() const { return boxName.getText() + " | " + xLine.getText() + " | " + yLine.getText(); }

private:
    void boxesChanged() override { syncBox(); }
    void selectionChanged() override { syncFromModel(); }
    void spacesChanged() override { syncFromModel(); }
    void libraryChanged() override { rebuildSampleList(); syncFromModel(); }
    void settingsChanged() override { syncFromModel(); }
    void sessionsChanged() override { rebuildSessions(); }
    void recorderChanged() override { syncRecorder(); }

    void rebuildSampleList();
    void rebuildSessions();
    void syncRecorder();
    void syncBox();
    void syncRegionLabels();

    Model& model;
    juce::AudioProcessorValueTreeState& apvts;
    bool updating = false;

    using Btn = ixi::ui::StyledButton;
    using Txt = ixi::ui::TextItem;
    struct ToggleRow
    {
        Txt name { ixi::ui::sans (11.0f), ixi::ui::slate700 };
        ixi::ui::SegmentedToggle seg;
        explicit ToggleRow (juce::Colour c) : seg ("OFF", "ON", c) {}
    };

    // SPACE
    ixi::ui::Heading spaceHead { "Space" };
    ixi::ui::Badge spaceBadge;
    Txt spaceLbl;
    ToggleRow onRow { juce::Colour (0xff059669) };
    Txt sampleLbl;
    Btn loadBtn { "Load Sample(s)", Btn::dark(), 11.0f };
    ixi::ui::ConfirmButton deleteSampleBtn { "delete", Btn::danger(), 10.0f }, deleteAllBtn { "delete all", Btn::danger(), 10.0f };
    Txt regionLbl;
    Txt regionIn { ixi::ui::mono (9.0f), ixi::ui::slate700 },
        regionLen { ixi::ui::mono (9.0f), juce::Colour (0xff1d4ed8), juce::Justification::centred },
        regionOut { ixi::ui::mono (9.0f), ixi::ui::slate700, juce::Justification::centredRight };

    // BOX
    ixi::ui::Heading boxHead { "Box" };
    ixi::ui::Badge boxBadge;
    Txt boxName { ixi::ui::sans (11.0f), ixi::ui::slate700 };
    Txt xLine { ixi::ui::mono (10.0f), ixi::ui::slate700 }, yLine { ixi::ui::mono (10.0f), ixi::ui::slate700 };
    juce::Rectangle<int> swatch;
    juce::Colour swatchColour = juce::Colours::transparentBlack;

    // SAMPLING
    ixi::ui::Heading samplingHead { "Sampling" };
    ixi::ui::Badge recBadge;
    RecMeter recMeter;
    Txt recSourceLbl, recStartLbl, recStartVal { ixi::ui::mono (10.0f), ixi::ui::slate700, juce::Justification::centredRight };
    juce::ComboBox recSourceBox;
    juce::Slider recThreshold { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    Btn recBtn { {}, Btn::danger(), 12.0f };
    double lastRecTick = 0;
    bool recBlink = false;

    // SETTINGS & SESSIONS
    ixi::ui::Heading settingsHead { "Settings & Sessions" };
    Txt bgLbl, bgHex { ixi::ui::mono (9.0f), ixi::ui::slate400 };
    Btn bgBtn { {}, Btn::normal(), 10.0f }, guidesBtn { "Hide Guides (G)", Btn::normal(), 11.0f };
    ToggleRow marksRow { juce::Colour (0xff2563eb) };

    std::vector<juce::Rectangle<int>> cards;
    std::vector<std::pair<int, int>> separators;   // card index, y
    int contentHeight = 900;
    juce::String shownBox;
};

class InspectorComponent : public juce::Component
{
public:
    InspectorComponent (Model& m, juce::AudioProcessorValueTreeState& a) : content (m, a)
    {
        viewport.setViewedComponent (&content, false);
        viewport.setScrollBarsShown (true, false);
        viewport.setScrollBarThickness (8);
        addAndMakeVisible (viewport);
    }
    void paint (juce::Graphics& g) override { g.fillAll (ixi::ui::panel); }
    void resized() override
    {
        viewport.setBounds (getLocalBounds());
        content.setSize (getWidth() - (getHeight() < content.idealHeight() ? 8 : 0), content.idealHeight());
    }
    InspectorContent content;
private:
    juce::Viewport viewport;
};

} // namespace grainbox
