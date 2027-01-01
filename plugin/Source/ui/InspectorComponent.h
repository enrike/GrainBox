// GrainBox — right panel in cards: SPACE, SAMPLING, SESSIONS, SETTINGS; the user moves and folds them (docs/DESIGN.md §5, guide §3).
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <JuceHeader.h>
#include "../Model.h"
#include "../ixi/look/IxiUiKit.h"
#include "../ixi/session/SessionRow.h"
#include "../ixi/ui/CardStack.h"
#include "../ixi/ui/RegionEditor.h"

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

class InspectorContent : public juce::Component, private Model::Listener
{
public:
    InspectorContent (Model&, juce::AudioProcessorValueTreeState&);
    ~InspectorContent() override;
    void tick();                       // ~15 Hz
    void syncFromModel();
    int idealHeight() const { return contentHeight; }
    std::function<void()> onToggleGuides, onLoadSamples, onSaveSession, onImportSession;
    std::function<void()> onHeightChanged;   // a card was folded or opened
    std::function<void()> onLoadImage;       // the active space's background image (decision 31)

    // cards that fold (guide §3): a click on the title line
    void setCardOpen (int card, bool open);
    bool isCardOpen (int card) const { return model.cardOpen[(size_t) card]; }
    /** The card's title line: the whole of it is the click target. */
    juce::Rectangle<int> foldLine (int card) const { return cards.getBounds (kCardNames[card]).withHeight (ixi::ui::FoldHead::kClosed); }
    bool cancelCardDrag() { return cards.cancelDrag(); }
    ixi::ui::CardStack& getCards() { return cards; }   // for the tests
    static constexpr const char* kCardNames[] = { "space", "sampling", "sessions", "settings" };   // in the saved state: they never change
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    juce::String spaceBadgeText() const { return spaceBadge.getText(); }
    juce::String sessionsBadgeText() const { return sessionsBadge.getText(); }
    bool sessionsBadgeShown() const { return sessionsBadge.isVisible(); }
    bool samplingControlsShown() const { return recSourceBox.isVisible(); }
    ixi::ui::ConfirmButton resetBtn { "reset to default", ixi::ui::StyledButton::danger(), 10.0f };
    // background image of the active space (guide §3, decision 31)
    ixi::ui::StyledButton imageBtn { "Load Image", ixi::ui::StyledButton::normal(), 10.0f },
                          imageX { ixi::ui::u8 (IXI_TIMES), ixi::ui::StyledButton::danger(), 12.0f };
    juce::Slider imageAmount { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    ixi::ui::SegmentedToggle imageFit { "Stretch", "Crop", ixi::ui::slate800 };

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

    // for the tests
    ixi::SessionRow sessionRow { "GrainBox" };
    juce::ComboBox sampleBox;
    ChoiceToggle spaceSeg { { "A", "B" }, ixi::ui::slate800 };
    ixi::ui::RegionSection region;   // the active space's region (guide §3, as Lauki)
    juce::ComboBox gridBox, scaleBox;
    juce::Slider recThreshold { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    juce::Slider recGain { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    ixi::ui::StyledButton bgBtn[NUM_SPACES];
    ixi::ui::Badge limiterBadge;       // how much it turns down, while it does
    ixi::ui::SegmentedToggle& limiterToggle() { return limiterRow.seg; }
    ixi::ui::SegmentedToggle& onToggle() { return onRow.seg; }
    juce::ComboBox& recSourceBoxForTests() { return recSourceBox; }

private:
    void selectionChanged() override { syncFromModel(); }
    void spacesChanged() override { syncFromModel(); }
    void libraryChanged() override { rebuildSampleList(); syncFromModel(); }
    void settingsChanged() override { syncFromModel(); }
    void sessionsChanged() override { rebuildSessions(); }
    void recorderChanged() override { syncRecorder(); }

    void rebuildSampleList();
    void rebuildSessions();
    void syncRecorder();
    void openColourPicker (int space);
    void syncRegion();
    void regionGesture (bool begin);
    int regionSpace = 0;   // the space a region drag acts on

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
    Txt pitchLbl, gridLbl;   // pitch grid of the active space (decision 23)

    // SAMPLING
    ixi::ui::Heading samplingHead { "Sampling" };
    ixi::ui::Badge recBadge;
    RecMeter recMeter;
    Txt recSourceLbl, recStartLbl, recStartVal { ixi::ui::mono (10.0f), ixi::ui::slate700, juce::Justification::centredRight };
    Txt recGainLbl, recGainVal { ixi::ui::mono (10.0f), ixi::ui::slate700, juce::Justification::centredRight };
    juce::ComboBox recSourceBox;
    Btn recBtn { {}, Btn::danger(), 12.0f };
    double lastRecTick = 0;
    bool recBlink = false;

    // SESSIONS, SETTINGS
    ixi::ui::Heading sessionsHead { "Sessions" }, settingsHead { "Settings" };
    ixi::ui::Badge sessionsBadge;
    std::array<bool, Model::NumFoldCards> laidOutOpen {};
    bool laidOutImage = false;   // the Amount and Fit rows show with an image
    void relayoutIfFoldsChanged();
    Txt bgLbl, imageLbl, amountLbl, fitLbl;
    Txt amountVal { ixi::ui::mono (10.0f), ixi::ui::slate700, juce::Justification::centredRight };
    Btn guidesBtn { "Hide Guides (G)", Btn::normal(), 11.0f };
    ToggleRow marksRow { juce::Colour (0xff2563eb) };
    ToggleRow limiterRow { juce::Colour (0xff059669) };   // it is about the sound, as On
    float shownReduction = 0;
    double shownReductionAt = 0;
    bool limiterWorks() const { return shownReduction <= -0.1f; }

    // each places its card in a column that starts at its corner, and returns its bottom
    int layOutSpace (juce::Rectangle<int>);
    int layOutSampling (juce::Rectangle<int>);
    int layOutSessions (juce::Rectangle<int>);
    int layOutSettings (juce::Rectangle<int>);
    void foldHead (juce::Rectangle<int> card, ixi::ui::Heading&, ixi::ui::Badge*);
    void labelled (juce::Rectangle<int> card, int& y, Txt&, juce::Component&, juce::Component* value, int labelWidth, int valueWidth, int height);
    void separator (int& y) { cards.separator (y + 6); y += 11; }
    void syncSpaceBadge();

    ixi::ui::CardStack cards { *this };
    bool laidOut = false;
    int contentHeight = 900;
};

class InspectorComponent : public juce::Component
{
public:
    InspectorComponent (Model& m, juce::AudioProcessorValueTreeState& a) : content (m, a)
    {
        content.onHeightChanged = [this] { resized(); };
        viewport.setViewedComponent (&content, false);
        viewport.setScrollBarsShown (true, false);
        viewport.setScrollBarThickness (8);
        addAndMakeVisible (viewport);
        // or a click on the panel gives the keyboard to its first menu, which takes the arrows (guide §10)
        for (juce::Component* c : { (juce::Component*) this, (juce::Component*) &viewport, (juce::Component*) &content })
            c->setMouseClickGrabsKeyboardFocus (false);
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
