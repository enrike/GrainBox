// GrainBox — editor. SPDX-License-Identifier: GPL-3.0-or-later
#include "PluginEditor.h"
#include "ui/HeldKeys.h"
#include "ixi/standalone/FullScreen.h"

using namespace juce;
using namespace grainbox;

GrainBoxEditor::GrainBoxEditor (GrainBoxProcessor& p)
    : AudioProcessorEditor (p), proc (p), topBar (p), field (p.model),
      inspector (p.model, p.apvts)
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (topBar);
    addAndMakeVisible (field);
    addAndMakeVisible (inspector);
    addChildComponent (exitFullBtn);
    exitFullBtn.setTooltip ("Back to the top bar and the panel (Esc, V or F11)");
    exitFullBtn.onClick = [this] { setFullScreen (false); };
    addChildComponent (help);
    addChildComponent (toastView);
    toastView.relayout = [this] { toastView.placeIn (field.getBounds()); };

    topBar.onHelp = [this] { help.setVisible (! help.isVisible()); if (help.isVisible()) help.toFront (false); };
    topBar.onToggleInspector = [this] { toggleInspector(); };
    topBar.onFullScreen = [this] { setFullScreen (true); };
    auto& c = inspector.content;
    c.onToggleGuides = [this] { toggleGuides(); };
    c.onLoadSamples = [this] { chooseSamples(); };
    c.onSaveSession = [this] { saveSession(); };
    c.onImportSession = [this] { importSession(); };
    c.onLoadImage = [this] { chooseImage(); };
    proc.model.addListener (this);

    setWantsKeyboardFocus (true);
    setResizable (true, true);
    setResizeLimits (860, 560, 4000, 3000);
    // tall enough for the whole right panel without a scroll bar, never bigger than the screen
    int w = 1280, h = 820;
    if (auto* d = Desktop::getInstance().getDisplays().getPrimaryDisplay())
    {
        w = jmin (w, (int) d->userBounds.getWidth() - 40);
        h = jmin (h, (int) d->userBounds.getHeight() - 60);
    }
    setSize (jmax (860, w), jmax (560, h));
    startTimerHz (15);
}

GrainBoxEditor::~GrainBoxEditor()
{
    setFullScreen (false);
    proc.model.removeListener (this);
    setLookAndFeel (nullptr);
}

void GrainBoxEditor::paint (Graphics& g) { g.fillAll (ixi::ui::panel); }

void GrainBoxEditor::paintOverChildren (Graphics& g)
{
    if (! dragging) return;
    g.fillAll (Colour (0xe6e5e7eb));
    if (dragSpace >= 0)
    {
        // the half that takes the sound
        const auto half = field.halfBounds (dragSpace).translated ((float) field.getX(), (float) field.getY());
        g.setColour (ixi::ui::blue.withAlpha (0.10f));
        g.fillRect (half);
        g.setColour (ixi::ui::blue);
        g.drawRect (half.reduced (2.0f), 2.0f);
    }
    g.setColour (ixi::ui::slate900);
    g.setFont (ixi::ui::sans (18.0f));
    g.drawText (dragSpace >= 0 ? "Drop audio files or an image (space " + String (grainbox::kSpaceNames[dragSpace]) + ") or .json sessions"
                               : String ("Drop audio files, an image or .json sessions"), getLocalBounds(), Justification::centred);
}

void GrainBoxEditor::fileDragMove (const StringArray&, int x, int y)
{
    const auto p = field.getLocalPoint (this, Point<int> (x, y)).toFloat();
    const int s = field.getLocalBounds().toFloat().contains (p) ? field.spaceAt (p) : -1;
    if (s != dragSpace) { dragSpace = s; repaint(); }
}

void GrainBoxEditor::resized()
{
    auto r = getLocalBounds();
    exitFullBtn.setBounds (getWidth() - 14 - 128, 10, 128, 26);
    if (fullScreen)
    {
        field.setBounds (r);
        help.setBounds (r);
        if (toastView.isVisible()) toastView.placeIn (field.getBounds());
        return;
    }
    topBar.setBounds (r.removeFromTop (44));
    if (inspectorVisible)
    {
        const int w = jlimit (300, 350, (int) (getWidth() * 0.25));
        inspector.setBounds (r.removeFromRight (w));
        r.removeFromRight (1);
    }
    field.setBounds (r);
    help.setBounds (getLocalBounds());
    if (toastView.isVisible()) toastView.placeIn (field.getBounds());
}

void GrainBoxEditor::toggleInspector()
{
    inspectorVisible = ! inspectorVisible;
    inspector.setVisible (inspectorVisible);
    topBar.setInspectorVisible (inspectorVisible);
    resized();
}

void GrainBoxEditor::setFullScreen (bool on)
{
    if (on == fullScreen) return;
    fullScreen = on;
    topBar.setVisible (! on);
    inspector.setVisible (! on && inspectorVisible);
    if (! on) exitFullBtn.setVisible (false);
    resized();
    // the standalone takes the whole screen (guide template); in a plugin the window is the host's, the field fills it
    ixi::setWindowFullScreen (*this, proc.wrapperType, on);
    if (on) proc.model.notifyToast (String::fromUTF8 ("Full screen \xc2\xb7 Esc or V: back"));
    grabKeyboardFocus();
}

void GrainBoxEditor::toggleFullScreenKey()
{
    if (fullKeyDown) return;   // auto-repeat of a held key
    fullKeyDown = true;
    setFullScreen (! fullScreen);
}

void GrainBoxEditor::updateExitButton (Point<int> mouse, bool buttonDown)
{
    // a press on the button itself keeps it (it clicks on release); any other drag hides it
    const bool show = fullScreen && ! help.isVisible() && getLocalBounds().contains (mouse) && mouse.y < 60
                      && (! buttonDown || exitFullBtn.isMouseButtonDown());
    if (show != exitFullBtn.isVisible())
    {
        exitFullBtn.setVisible (show);
        if (show) exitFullBtn.toFront (false);
    }
}

void GrainBoxEditor::toggleGuides()
{
    proc.model.guidesVisible = ! proc.model.guidesVisible;
    proc.model.notifySettings();
    proc.model.notifyToast (proc.model.guidesVisible ? "Guides shown." : "Guides hidden.");
}

void GrainBoxEditor::timerCallback()
{
    topBar.tick();
    inspector.content.tick();
    if (! fullScreen) maximise.remember (*this);   // not the full-screen bounds (guide §3)
    else updateExitButton (getMouseXYRelative(), ModifierKeys::currentModifiers.isAnyMouseButtonDown());
    keyStateChanged (false);
    if (! focusedOnce && isShowing())   // once: the keys work without clicking first
    {
        focusedOnce = true;
        grabKeyboardFocus();
    }
}

// ---------------------------------------------------------------- keys
bool GrainBoxEditor::keyStateChanged (bool)
{
    if (spaceDown && ! isKeyReallyDown (' ')) spaceDown = false;
    // V / F11 held repeat: ignored until released, or full screen would go in and out (guide §3)
    if (fullKeyDown && ! isKeyReallyDown ('v') && ! KeyPress::isKeyCurrentlyDown ('V') && ! KeyPress::isKeyCurrentlyDown (KeyPress::F11Key)
        #if JUCE_LINUX || JUCE_BSD
        && ! isKeyReallyDown (0xffc8)   // XK_F11
        #endif
       )
        fullKeyDown = false;
    return false;
}

bool GrainBoxEditor::keyPressed (const KeyPress& k)
{
    auto& model = proc.model;
    const auto mods = k.getModifiers();
    if (k == KeyPress::escapeKey)
    {
        if (help.isVisible()) { help.setVisible (false); return true; }
        if (fullScreen) { setFullScreen (false); return true; }   // the first Esc only leaves: the sound goes on
        unfocusAllComponents();
        model.setPlaying (false);      // every sound fades out (as Space)
        topBar.tick();
        return true;
    }
    if (dynamic_cast<TextEditor*> (Component::getCurrentlyFocusedComponent()) != nullptr && ! help.isVisible()) return false;
    const juce_wchar ch = CharacterFunctions::toLowerCase (k.getTextCharacter());
    if (k.isKeyCode (KeyPress::F11Key) && ! mods.isAnyModifierKeyDown()) { toggleFullScreenKey(); return true; }
    if (help.isVisible())
    {
        if (ch == 'h' || ch == '?') { help.setVisible (false); return true; }
        return false;
    }
    if ((mods.isCommandDown() || mods.isCtrlDown()) && CharacterFunctions::toUpperCase ((juce_wchar) k.getKeyCode()) == 'A')
    {
        model.selectAllInActiveSpace();
        return true;
    }
    if (mods.isCommandDown() || mods.isCtrlDown() || mods.isAltDown()) return false;

    const float step = mods.isShiftDown() ? 0.05f : 0.01f;   // DESIGN §5 (18)
    if (k.isKeyCode (KeyPress::leftKey))  { model.nudgeSelected (-step, 0); return true; }
    if (k.isKeyCode (KeyPress::rightKey)) { model.nudgeSelected (step, 0); return true; }
    if (k.isKeyCode (KeyPress::upKey))    { model.nudgeSelected (0, step); return true; }
    if (k.isKeyCode (KeyPress::downKey))  { model.nudgeSelected (0, -step); return true; }
    if (k.getKeyCode() == KeyPress::spaceKey)
    {
        if (! spaceDown) { spaceDown = true; model.togglePlay(); topBar.tick(); }   // auto-repeat does not toggle again
        return true;
    }
    if (k.getKeyCode() == KeyPress::tabKey)
    {
        model.setActiveSpace (1 - model.activeSpace);
        model.notifyToast ("Active space: " + String (grainbox::kSpaceNames[model.activeSpace]) + ".");
        return true;
    }
    if (ch >= '0' && ch <= '9')
    {
        model.selectBoxInActiveSpace (ch == '0' ? 9 : (int) (ch - '1'));
        return true;
    }
    switch (ch)
    {
        case 'h': case '?': help.setVisible (true); help.toFront (false); return true;
        case 'g': toggleGuides(); return true;
        case 'v': toggleFullScreenKey(); return true;
        case 'r': model.toggleRecorder(); return true;
        default: break;
    }
    return false;
}

// ---------------------------------------------------------------- files
bool GrainBoxEditor::isInterestedInFileDrag (const StringArray& files)
{
    for (auto& f : files)
        if (File (f).hasFileExtension ("json;wav;mp3;ogg;flac;aiff;aif;m4a;aac;opus;webm;png;jpg;jpeg") || File (f).isDirectory()) return true;
    return false;
}

void GrainBoxEditor::filesDropped (const StringArray& paths, int x, int y)
{
    fileDragMove ({}, x, y);
    const int target = dragSpace;
    dragging = false;
    dragSpace = -1;
    repaint();
    Array<File> files;
    for (auto& p : paths)
    {
        File f (p);
        if (f.isDirectory()) files.addArray (f.findChildFiles (File::findFiles, false));
        else files.add (f);
    }
    openFiles (files, target);
}

void GrainBoxEditor::openFiles (const Array<File>& files, int targetSpace)
{
    auto& model = proc.model;
    Array<File> audio;
    String firstKey;
    StringArray skipped;
    int count = 0;
    bool imageDone = false;
    for (auto& f : files)
    {
        if (f.hasFileExtension ("png;jpg;jpeg"))
        {
            // a picture is the background of the half it was dropped on (decision 31); one per drop
            if (! imageDone) model.loadImageFile (targetSpace >= 0 ? targetSpace : model.activeSpace, f);
            imageDone = true;
            continue;
        }
        if (! f.hasFileExtension ("json")) { audio.add (f); continue; }
        const auto parsed = JSON::parse (f.loadFileAsString());
        if (! model.store.isSessionObject (parsed)) { skipped.add (f.getFileName()); continue; }
        {
            const ScopedLock sl (model.store.lock);
            model.store.sessions[f.getFileName()] = { f, parsed };
        }
        if (firstKey.isEmpty()) firstKey = f.getFileName();
        ++count;
    }
    if (count > 0 || ! skipped.isEmpty())
    {
        int index = -1, i = 0;
        for (auto& [key, e] : model.store.sessions) { if (key == firstKey) index = i; ++i; }
        String msg = index >= 0 ? model.selectSession (index) : String ("Nothing imported.");
        if (! skipped.isEmpty()) msg << " Not GrainBox sessions: " << skipped.joinIntoString (", ") << ".";
        model.notifySessions();
        model.notifyToast (msg);
    }
    if (! audio.isEmpty()) model.importAudioFiles (audio, targetSpace);
}

void GrainBoxEditor::chooseSamples()
{
    chooser = std::make_unique<FileChooser> ("Load Sample(s)", File::getSpecialLocation (File::userMusicDirectory),
                                             // both cases: zenity / kdialog (Linux) match the patterns case-sensitively
                                             "*.wav;*.mp3;*.ogg;*.flac;*.aiff;*.aif;*.m4a;*.aac;"
                                             "*.WAV;*.MP3;*.OGG;*.FLAC;*.AIFF;*.AIF;*.M4A;*.AAC");
    SafePointer<GrainBoxEditor> safe (this);
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::canSelectMultipleItems,
                          [safe] (const FileChooser& fc)
                          {
                              if (safe != nullptr && ! fc.getResults().isEmpty()) safe->proc.model.importAudioFiles (fc.getResults());
                          });
}

void GrainBoxEditor::chooseImage()
{
    chooser = std::make_unique<FileChooser> ("Background image for space " + String (grainbox::kSpaceNames[proc.model.activeSpace]),
                                             File::getSpecialLocation (File::userPicturesDirectory),
                                             "*.png;*.jpg;*.jpeg;*.PNG;*.JPG;*.JPEG");
    SafePointer<GrainBoxEditor> safe (this);
    const int space = proc.model.activeSpace;
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                          [safe, space] (const FileChooser& fc)
                          {
                              if (safe != nullptr && fc.getResult() != File()) safe->proc.model.loadImageFile (space, fc.getResult());
                          });
}

void GrainBoxEditor::saveSession()
{
    SafePointer<GrainBoxEditor> safe (this);
    proc.model.store.saveWithDialog (chooser, lastSessionDir, proc.model.currentSampleName(), [safe] (const String& msg)
    {
        if (safe == nullptr) return;
        safe->proc.model.notifySessions();
        safe->proc.model.notifyToast (msg);
    });
}

void GrainBoxEditor::importSession()
{
    SafePointer<GrainBoxEditor> safe (this);
    proc.model.store.importWithDialog (chooser, lastSessionDir, [safe] (int index, const String& msg)
    {
        if (safe == nullptr) return;
        auto& m = safe->proc.model;
        String text = msg;
        if (index >= 0) text = m.selectSession (index) + " " + msg;
        m.notifySessions();
        m.notifyToast (text);
    });
}
