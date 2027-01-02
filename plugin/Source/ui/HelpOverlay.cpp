// GrainBox — quick help. SPDX-License-Identifier: GPL-3.0-or-later
#include "HelpOverlay.h"

namespace grainbox
{
using namespace juce;
using namespace ixi::ui;

const char* const HELP_TEXT = R"(THE IDEA
GrainBox is a granular sampler with two grain spaces, A (left half) and B (right half). Each space cuts its own sound into short grains and plays many of them at once, through its own reverb. In each space ten coloured boxes set how: where a box is, left <-> right (X) and bottom <-> top (Y), sets one or two values of the sound. Move the boxes and the texture changes while it plays.

GET STARTED
- GrainBox opens with a sound inside, amiu, in both spaces: press Play and it sounds. It is a sample like any other: once deleted it does not come back by itself.
- Load a sound: Load Sample(s) in the SPACE card, or drop audio files on a half of the field (that space takes it). It also goes to the other space if that one has none.
- Press Play (top bar, or Space). GrainBox starts stopped.
- Drag the boxes. The Blue box chooses where in the sound the grains come from: the waveform under it is the sound (or its region), start on the left, end on the right.

THE TWO SPACES
- A and B play together, each with its own sound, region, boxes and reverb. Click a half (or press Tab) to make it the active space: the SPACE card and the keys 1...0 act on it, and its letter is blue.
- Double-click the background of a half (or use On / Off in the SPACE card) to switch that space on or off; an off space fades out and shows a grey veil.
- Right-click a half: its menu (it opens when you let go). turn off / turn on; import sound and sound, for that space; copy sound to the other space (the sound and its region); copy all (also the boxes and the pitch grid; the other space keeps its On / Off, its background and its image); stop / play, as the button.
- Drag with the right button from one half to the other: copies the sound; with Shift, all. The label next to the pointer says which. Esc, or letting go in the same half, copies nothing.

THE BOXES (key, colour: X | Y)
1  Orange: grain duration (0.01 to 1.5 s) | grains per second (1 to 60)
2  Pale orange: random width of the duration (0 to 0.4 s) | how often it changes (0 to 10 Hz)
3  Red: - | rate, the playback speed of each grain (-2 to +2: 1 = as recorded, 0 = still, below 0 = backwards)
4  Pale red: random width of the rate (0 to 0.3) | how often it changes (0 to 10 Hz)
5  Blue: position of the grains in the sound (start of the region on the left, end on the right) | -
6  Pale blue: random width of the position (0 to 0.4 s) | how often it changes (0 to 10 Hz)
7  Yellow: pan spread (grains spread from the centre to both sides) | amplitude
8  Green: - | reverb send
9  Violet: comb delay of the reverb (x 0.01 to 6) | comb decay (0.01 to 10 s)
0  Teal: allpass delay of the reverb (x 0.01 to 10) | allpass decay (0.01 to 20 s)
- A random rate of 0 Hz keeps its last random value. The dotted lines join each box to the box that varies it at random (and Green to the two reverb boxes).
- Click selects a box (and makes its space active); Shift / Ctrl / Cmd + click adds or removes boxes; drag on empty space to box-select over both halves. Ctrl / Cmd + A selects the ten boxes of the active space; 1...9 and 0 select one of them.
- Drag a box to move it (the selected boxes move together; each stays inside its half). Arrow keys move the selection (Shift: five times more).
- Hovering a box shows its values (and a label next to a box you drag). Every box axis is also a plugin parameter, so a host can automate it (the box moves).
- Each grain draws a thin line on the field where it reads the sound (Grain marks, in SETTINGS).

SOUNDS AND REGIONS
- The Sample menu (SPACE card) chooses the sound of the active space from the library. Stereo files are played as mono; files longer than 30 minutes are not loaded. Under it: Load Sample(s); delete (click twice) removes the sample shown from the library (a space that used it takes the next one); delete all (click twice) empties the library. The files on disk are never touched.
- Region (Start / End): the part of the sound the active space uses. Drag the handles to set the start and the end (a click outside the band moves the nearest one there), drag the band to move both; Full or a double-click goes back to the whole sound. Under it: In, Dur and Out in seconds. Grains wrap inside the region.

PITCH GRID
- Pitch grid (SPACE card, one per space) sets what the Red box (rate) of the active space sticks to: Off = free; Cents = the cent marks (10 or 50 cents, as the field's height allows); Scale = the notes of the chosen scale (sixteen; Pelog has its real tuning, between semitones); Harmonic = the harmonic series of rate 1/8 (the rates 1/8, 2/8, 3/8... up to 2; the sample's own pitch is h8). The root of every scale is the sample's own pitch (rate 1).
- With Scale and Harmonic every grain also plays on the grid, the random part of the Pale red box included. The grid works the same below the middle (backwards); near the middle the Red box lands on 0 (silence). The arrow keys move a Red box to the next grid line.
- With the guides on, the grid's lines are drawn on the space's half: the root and its octaves (h1, h2, h4...) stronger.

SAMPLING
- Records a sound into the library. Source: Input 1, Input 2, Input 1+2 (stereo), GrainBox output (after the master Vol) or Input + GrainBox output.
- The inputs are the ones chosen in Options > Audio/MIDI Settings. In a plugin the host has to give GrainBox an audio input (not every host does it for an instrument); GrainBox output can always be recorded. The input is never heard through GrainBox.
- Gain sets the level of the source before the meter and Start at, one value per source (double-click: back to the default). The GrainBox output sources start at +14.1 dB: GrainBox plays a sound below its own level, so a recording of the output would otherwise come back quieter each time it is sampled again. The inputs start at 0 dB.
- Start at (off when all the way left) waits until the sound reaches that level (the amber mark on the meter).
- Sample (or R) starts, and again stops. Each recording is saved at once as Music/GrainBox/recordings/rec-001.wav, rec-002.wav... (32-bit float), added to the library and given to the active space. Recordings stop by themselves after 1 minute.

SESSIONS, SETTINGS, TOP BAR
- The cards of the panel move: drag one by the small bar at its top (Esc lets it go). They all fold: click their title line (the triangle), or double-click the bar. Closed, SPACE shows its letter and its sound, SAMPLING its meter and READY / WAITING / REC, and SESSIONS the session's name. They stay as you leave them (the first time SAMPLING and SESSIONS are closed); reset to default puts them back. R samples with SAMPLING closed too.
- Session: Save writes everything to a .json file (grainbox-<sample>-<date>.json): the boxes of both spaces, their sounds, regions and On / Off, the settings and the list of samples. The audio itself is not copied: samples are found by their path or, if they moved, next to the .json file; missing ones are listed and link automatically once you load them.
- save with sounds writes everything in one file, <name>.ixisession: the session, its sounds and the background images, to keep it or take it to another computer. The sounds go as FLAC where nothing is lost, and the message says how big the file is. Import it, or drop it on the window; its sounds are written in Music/GrainBox/sessions.
- Saved and imported sessions go to the menu (kept when you close GrainBox). Pick one to load it; pick the current one again to go back to how it was saved. Switching sessions never starts or stops Play. Import accepts several files (also dropped on the window): the first one is loaded. Sessions of other apps are refused. The x removes the selected session from the menu (the file stays).
- Presets: 1 Calm, 2 Rhythm, 3 Melody and 4 Extreme are in the Session menu from the start. They set the boxes of both spaces and the settings, but each space keeps its sound and its background image; with nothing loaded, load a sample to hear them (it goes to both spaces). x takes one off the list (import its file from presets/ to bring it back); Save after changing one writes a new file.
- new session (click twice): the boxes back to their starting places, whole sounds and the default settings (also the background colours, no images); the samples and the menu are kept. reset to default (SETTINGS, click twice): the settings back to default (backgrounds, guides, grain marks, pitch grids, master Vol, limiter on, both spaces on) and the panel's cards to their places; boxes, samples and sessions are kept.
- Background A and B change the colour of each half (B is a little darker by default, so the two spaces read apart); Guides (G) shows or hides the waveform, the pitch grid, the names and the placeholder text; Grain marks shows or hides the grain lines.
- The plugin state saved by your DAW includes the boxes, the regions and the sample paths, which are reloaded automatically.
- Limiter (SETTINGS, on at first): when the output goes over 0 dB it turns the volume down for a moment instead of distorting; under 0 dB the sound is the same. While it works, an amber label next to its name says how much it takes off: lower Vol, or the Yellow boxes, and it goes. The sound comes out 3 ms later, also with it off (a DAW makes up for it).
- If the sample rate changes while something is being recorded (another sound card), the recording ends there and is kept.
- The mouse wheel over a slider scrolls the panel; it never changes a value.
- Top bar: Play / Stop; CPU load and grains sounding; L/R meters in dBFS with peak values (red above 0 dB, click to reset); master Vol; Rec WAV records the master output (24-bit stereo) to Music/GrainBox until you press Stop Rec (if nothing played meanwhile, no file is kept).
- The panel button (top bar, a frame with its right part marked) hides or shows the right panel. The full screen button (four corners; or V / F11) leaves only the field, to play live, project or film it: the keys, menus, Help and messages go on working, the guides stay (G). Esc, V or F11 come back (the sound goes on); moving the pointer to the top shows Exit Full Screen. In a plugin the field fills the plugin's window. Not saved: GrainBox always opens with its controls.
- Image A / B (SETTINGS) puts a picture of yours behind the active space's half: a score, a graphic score, a map or a photo to play over (PNG or JPG; you can also drop it on a half). Amount mixes it with the background colour; Fit stretches it to the half (each box stays on the same point of the picture) or crops it keeping its proportions. It is only seen, never changes the sound; G hides the guides, not the picture. Sessions keep a link to the file, not a copy, as with the samples (save with sounds does copy it): keep the picture next to the session file, or where it was. If it is not found, the half shows its plain colour, a red message says which file is missing and the session keeps the link. reset to default and new session remove it.
- Standalone app: on Linux it plays through the default sound card of the system until you choose another in Options. Options only has the audio settings; use Session to save and load.

SHORTCUTS
Space ................. Play / stop
Tab ................... Switch the active space (A / B)
1 ... 9, 0 ............ Select a box of the active space
Arrows (+Shift) ....... Move the selected boxes (a Red box on a grid: to the next line)
Ctrl / Cmd + A ........ Select the boxes of the active space
Right click ........... Menu of the space
Right drag (+Shift) ... Copy the sound (all) to the other space
Double click .......... Space on / off (on the background)
G ..................... Show / hide guides
V / F11 ............... Full screen (only the field) on / off
R ..................... Sampling on / off
Esc ................... One step back: cancel a drag / close this help / leave full screen / clear the selection.
                        It never stops the sound: that is Space
H / ? ................. This help

grainBox 0.1 Beta was made by ixi software in 2004 with SuperCollider 3; this is its JUCE version, by www.ixi-audio.net.
GrainBox is free software under the GNU GPL v3 or later.)";

HelpOverlay::HelpOverlay()
{
    body.setMultiLine (true, true);
    body.setReadOnly (true);
    body.setScrollbarsShown (true);
    body.setCaretVisible (false);
    body.setFont (sans (12.5f));
    body.setColour (TextEditor::backgroundColourId, Colours::white);
    body.setColour (TextEditor::outlineColourId, Colours::transparentBlack);
    body.setColour (TextEditor::focusedOutlineColourId, Colours::transparentBlack);
    body.setColour (TextEditor::textColourId, slate700);
    body.setText (String::fromUTF8 (HELP_TEXT), false);
    body.setWantsKeyboardFocus (false);
    addAndMakeVisible (body);
    closeBtn.onClick = [this] { setVisible (false); };
    addAndMakeVisible (closeBtn);
}

void HelpOverlay::paint (Graphics& g)
{
    g.fillAll (slate900.withAlpha (0.45f));
    g.setColour (Colours::white); g.fillRoundedRectangle (panelArea.toFloat(), 8.0f);
    g.setColour (slate800); g.drawRoundedRectangle (panelArea.toFloat().reduced (0.5f), 8.0f, 1.0f);
    g.setColour (slate900); g.setFont (sans (15.0f, true));
    g.drawText ("GrainBox", panelArea.getX() + 16, panelArea.getY() + 10, 100, 22, Justification::centredLeft);
    g.setColour (muted); g.setFont (sans (11.0f));
    g.drawText ("quick help", panelArea.getX() + 114, panelArea.getY() + 10, 100, 22, Justification::centredLeft);
    g.setFont (mono (9.0f));
    g.drawText ("Esc to close", panelArea.getRight() - 116, panelArea.getY() + 10, 100, 22, Justification::centredRight);
    g.setColour (slate200);
    g.fillRect (panelArea.getX(), panelArea.getY() + 40, panelArea.getWidth(), 1);
    g.fillRect (panelArea.getX(), panelArea.getBottom() - 48, panelArea.getWidth(), 1);
}

void HelpOverlay::resized()
{
    panelArea = getLocalBounds().reduced (16).withSizeKeepingCentre (std::min (680, getWidth() - 32), std::min (760, (int) (getHeight() * 0.88)));
    body.setBounds (panelArea.getX() + 12, panelArea.getY() + 44, panelArea.getWidth() - 24, panelArea.getHeight() - 96);
    closeBtn.setBounds (panelArea.getRight() - 16 - 70, panelArea.getBottom() - 38, 70, 28);
}

} // namespace grainbox
