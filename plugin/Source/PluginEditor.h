// GrainBox — editor: top bar, field, right panel, help, toasts, keys and files.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "PluginProcessor.h"
#include "ui/TopBar.h"
#include "ui/FieldComponent.h"
#include "ui/InspectorComponent.h"
#include "ui/HelpOverlay.h"
#include "ixi/ui/Toast.h"
#include "ixi/standalone/MaximiseButton.h"

class GrainBoxEditor : public juce::AudioProcessorEditor,
                         public juce::FileDragAndDropTarget,
                         private grainbox::Model::Listener,
                         private juce::Timer
{
public:
    explicit GrainBoxEditor (GrainBoxProcessor&);
    ~GrainBoxEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void parentHierarchyChanged() override { maximise.attach (*this, proc.wrapperType); }
    bool keyPressed (const juce::KeyPress&) override;
    bool keyStateChanged (bool isKeyDown) override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int x, int y) override { dragging = true; fileDragMove ({}, x, y); repaint(); }
    void fileDragMove (const juce::StringArray&, int x, int y) override;
    void fileDragExit (const juce::StringArray&) override { dragging = false; repaint(); }
    void filesDropped (const juce::StringArray&, int x, int y) override;

    // for the tests
    grainbox::FieldComponent& getField() { return field; }
    grainbox::InspectorComponent& getInspector() { return inspector; }
    grainbox::HelpOverlay& getHelp() { return help; }
    grainbox::TopBar& getTopBar() { return topBar; }
    ixi::Toast& getToast() { return toastView; }
    void openFiles (const juce::Array<juce::File>& files, int targetSpace = -1);

    // full screen (guide §3): only the field; V / F11 in and out, Esc out (not saved)
    void setFullScreen (bool on);
    bool isFullScreen() const { return fullScreen; }
    /** The "Exit Full Screen" button shows while the pointer is within 60 px of the top and nothing is dragged. */
    void updateExitButton (juce::Point<int> mouse, bool buttonDown);
    bool exitButtonShown() const { return exitFullBtn.isVisible(); }

private:
    void timerCallback() override;
    void toast (const juce::String& s, bool isError) override { toastView.show (s, isError); toastView.toFront (false); }
    void toggleInspector();
    void toggleGuides();
    void chooseSamples (int space = -1);   // -1: the active one when they are loaded
    void chooseImage();
    void saveSession();
    void importSession();
    void saveWithSounds();
    void sessionsImported (int index, const juce::String& msg);

    GrainBoxProcessor& proc;
    ixi::ui::IxiLookAndFeel lnf;
    grainbox::TopBar topBar;
    grainbox::FieldComponent field;
    grainbox::InspectorComponent inspector;
    grainbox::HelpOverlay help;
    ixi::Toast toastView;
    ixi::MaximiseButton maximise;
    juce::TooltipWindow tooltips { this, 600 };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::File lastSessionDir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);

    ixi::ui::StyledButton exitFullBtn { "Exit Full Screen", ixi::ui::StyledButton::normal(), 12.0f };
    bool inspectorVisible = true, dragging = false, focusedOnce = false, fullScreen = false;
    int dragSpace = -1;                 // the half under a file drag
    bool spaceDown = false, fullKeyDown = false, escDown = false, rDown = false, wasModal = false;
    void toggleFullScreenKey();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GrainBoxEditor)
};
