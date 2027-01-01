# Decisions

Decisions taken with the owner while building GrainBox. Shared ones go to ixi-juce-guide.
Numbers refer to the questions in `docs/ORIGINAL.md` §7; §-references without a file are to `ORIGINAL.md`.

## From the analysis of the original (2026-12-16)

The owner accepted every proposal of `ORIGINAL.md` §7. Where a question offered options without a clear proposal,
the choice made here is marked *(chosen in the session)*, so the owner can change it when reviewing.

- **Port scope**: the two spaces, the boxes, the interaction and the sound process are ported; the Cocoa GUI is not.
  The UI follows ixi-juce-guide (top bar, right panel in cards, toasts, sessions…).
- **(1) Material**: port the **2004 app** (`grainbox_mac_osx.sit`); the later ixiQuarks `XiiGrainBox` is only a
  source of ideas.
- **(2) Two spaces**: the field (the whole window but the top bar and the panel) is split into **two halves side by
  side, A | B**, with a thin separator; each half is a full-height space with its own sound.
- **(3) Boxes**: **10 fixed boxes per space**, the original colours (with their alpha), the original connections, no
  create / delete. Drawn as **14 px squares**; connections as thin dotted lines (guide §3).
- **(4) Selection**: click selects a box (guide §3 selection mark, not the original's white box); Shift-click and box
  selection add boxes, **also across both spaces** *(chosen in the session)*; dragging moves all selected boxes by the
  same amount, each one kept inside its own space; arrows nudge (Shift × 5). Del does nothing.
- **(5) Ranges**: the original ranges and warps (§2.2), except **grain duration 0.01 … 1.5 s** (exp; the original box
  stopped at 0.1 s). Values are continuous (no 0.01 rounding; rounding only for display).
- **(6) Pitch**: the original **rate −2 … +2, linear** on Red Y (0 = silence, below = backwards). v0.1.0 had no pitch
  Grid; the owner asked for it after trying v0.1.0: see decision 23 (the axis stays linear rate).
- **(7) Start values and positions**: the sound **always follows the boxes**, from the start (fixes §6.2). The default
  layout is the original's with the random parts drawn once and fixed (`DESIGN.md` §3), so `new session` is
  reproducible.
- **(8) Bugs of §6**: all fixed: true stereo out, Blue range per sound, reverb delays usable over the whole box,
  interpolated allpass, no clicks from negative durations (each grain at least 0.01 s), library instead of a folder,
  nothing overwritten, no unused windows.
- **(9) Reverb**: the original comb + allpass reverb **per space**, with the fixed delay set of the compiled
  `granny.scsyndef` (§3.4).
- **(10) Sounds**: any file accepted, **stereo mixed to mono**; one **shared sample library** (Load Sample(s) / delete
  / delete all, guide §3) with a **Sample menu per space**; **Region (Start / Len) per space** (guide): Blue X spans
  the region and grains wrap inside it.
- **(11) Field drawing**: each half shows its sound's **waveform** (the region) faintly, and the **grains** being
  played as short marks at their read position, fading.
- **(12) Box info**: a **tooltip** on the field while hovering a box and the same text in a label next to a dragged
  box; the full legend in Help. No typed values *(chosen in the session)*. The v0.1.0 **BOX card** (selected box
  and a colour legend) was **removed** after the owner tried v0.1.0: it added nothing to what the field shows.
- **(13) Play / Stop**: button in the top bar and Space, as Slicer / StockSynth; **starts stopped**. Each space has
  its own **On / Off** (in its card; a double-click on a half switches it too; it was the right-click until decision 37).
- **(14) Recording**: the guide's **Rec WAV** (top bar) replaces `record`; the guide's **SAMPLING card (R)** is in
  v0.1.0.
- **(15) Plugin type**: **instrument** (as SpinDrum / StockSynth); optional audio input only for sampling; MIDI input
  declared and unused. No effect mode.
- **(16) Host parameters**: each space's 17 box parameters are host parameters (34), plus region start / end and
  On / Off per space, Play and master Vol. A box's position **is** its parameters' normalised values; the 3 unused
  axes (Red X, Blue Y, Green X) are state.
- **(17) Grains**: a pool of **128 grains per space** (the original had 63); when it is full, new grains are dropped
  (as `TGrains`). The top bar's engine badge shows **CPU %** and the **grains in use**.
- **(18) Keys**: Space = Play / Stop · Esc = one step back, never stops the sound (decision 35; it used to stop) · H / ? = Help · G = guides · R = sampling ·
  arrows = nudge the selection (Shift × 5) · Ctrl/Cmd+A = select all boxes of the active space · Tab = switch the
  active space · 1…9, 0 = select box 1…10 of the active space (legend order, `DESIGN.md` §5).
- **(19) Automatic motion**: none in v0.1.0.
- **(20) Demo sample**: the owner approved two of the original's demo sounds, `amiu.aif` and `hole.aif` (mono, 16-bit,
  44.1 kHz), as the test and screenshot sounds, in `plugin/tests/data/` as they are. Nothing was embedded in the
  binary until decision 42; the 2004 screenshot stays out of `docs/`.
- **(21) Repository**: `main` starts with an initial commit holding a short README and the LICENSE (as StockSynth),
  pushed with the first "sube"; the work branches go on top of it.
- **(22) Name**: **GrainBox** (app, plugin, Help), plugin code `Grbx`.

## After trying v0.1.0 (2026-12-17)

- **BOX card removed** (owner): it repeated the field's tooltip and drag label (decision 12).
- **(23) Pitch grid, one per space** (owner: "como Lauki y las demás apps"; one per space and the Red axis kept as
  linear rate, the session's proposals, answered "A"). The guide's Grid (Off / Cents / Scale / Harmonic, the same
  scales, ids, names, toasts and drawing as Lauki, `ixi/snippets/PitchGrid.h` from the guide's templates), adapted to
  the rate axis in `dsp/RateGrid.h`:
  - a rate r is the pitch 12·log2|r| st (rate 1 = 0 st = the root of every scale); the grid works on |r| and keeps
    the sign (backwards mirrors forwards). Pitch range of the grid: −36 st (rate 1/8) … +12 st (rate 2, the top);
  - Harmonic = the harmonic series of the lowest pitch, rate 1/8: the rates k/8, evenly spaced on the linear axis,
    with the sample's own pitch as h8;
  - Cents: 10-cent steps where they are at least 3 px apart at that rate, else 50 (Lauki's rule per position, 3 px
    instead of 2 so the ruler stays readable); drawn as Lauki's: a dashed line per semitone, the ruler of ticks on
    the left at those marks, semitone labels every 1, 2, 3, 6 or 12 st as each octave has room;
  - a dragged Red box near the middle (|r| < 1/16) lands on 0 (silence stays reachable); arrows step a Red box to
    the next grid line (0 and both signs included);
  - Scale / Harmonic also quantise the rate every grain plays (Red + the Pale red random), in the engine; 0 stays 0;
  - per space: host parameters `a_pitchGrid` / `a_scale` (as Lauki's `pitchGrid` / `scale`), the Grid row in the
    SPACE card for the active space, as its own part under a line and the title "Pitch grid (Red box)" (the owner
    first asked for a separate card as in the other apps, then preferred it in SPACE, set apart from the sample), the lines on that space's half (with the guides), stored per space in the
    session (`pitchGrid`, `scale` ids). `reset to default` puts both grids Off / Minor pentatonic; so does
    `new session` since 25 Dec 2026 (decision 31).
- **(24) Background per space** (owner: "un color de fondo más oscuro para distinguir los dos espacios"; two
  swatches, the session's proposal): `Background [A] [B] | Hide Guides (G)` (the swatches carry the space's
  letter; the hex is in their tooltips). Default **A white, B slate 200 `#e2e8f0`** (first tried slate 100: too
  close to white). The waveform colour follows each half's background. Sessions store `backgroundColor` per space;
  a v0.1.0 session's single colour goes to both.
- **(25) Shared look decisions** (owner, after `docs/DESIGN-REVIEW.md`; written in the guide for every app): the
  **ixi logo is the link** to www.ixi-audio.net (no text link; `ixi::ui::LogoLink`); **Hide Panel** with the panel
  icon and its text (as Slicer); **Region as Lauki** — "Region (Start / End)", a small Full button, the waveform
  with handles, In / Dur: / Out under it, click outside the band moves the nearest edge, double-click resets
  (`ixi/ui/RegionEditor.h`, new guide template; the region stays two host parameters per space, a drag, Full and
  the double-click are one gesture each); empty Sample menu "— Choose or import audio —"; no hex next to the
  Background swatches; Load Sample(s) without an icon; "Pitch Range" + Grid in SETTINGS in every app **except
  GrainBox** (per space in SPACE, decision 23).

## After v0.1.0 (2026-12-21)

- **(26) Robustness fixes from Slicer's code review** (Slicer v0.4.1, guide §6 / §10; owner: "aplícalos"):
  - host bypass = silence (`processBlockBypassed` clears the buffer: with the input bus on, JUCE's default passed
    the input to the output);
  - the output channels come from the output bus, not the buffer (it has max (in, out) channels): a mono output
    with a stereo input gets the mono downmix on channel 0;
  - Rec WAV stopped with no frames written (engine not running) deletes the file and says "Nothing was recorded.";
  - sample loading: files longer than 30 minutes (`MAX_SAMPLE_MINUTES`; a damaged FLAC / Ogg header can claim
    hours) are refused with a toast instead of cut at 115 M samples; read in 1M-frame chunks mixed to mono on the way
    (no whole-file stereo buffer), stops between files and chunks when the processor goes away, `std::bad_alloc`
    caught (an exception on the loader thread would end the app or the host);
  - the SAMPLING recorder's `process` returns before `prepare()` (it looped for ever with an empty scratch buffer);
  - `IxiUiKit.h` from the guide: `StyledButton` repaints only on a real change;
  - tests: Rec WAV format and frame count, empty recording, bypass, mono output with a stereo input, recorder
    before prepare, a FLAC header claiming 9 h; ASan + UBSan and TSan runs of the tests.
  - Not needed here: host gestures on a cancelled drag (the field ends them on a lost mouse-up and in its
    destructor); master gain as one vector multiply (GrainBox's is part of its per-sample mixing loop).

- **(27) Numbered pitch references with the grid Off: exception** (owner, 2026-12-22). The shared rule (SpinDrum,
  guide §3: at least 3 numbered pitch references in view in every grid mode, step chosen by the Pitch Range) is met
  here with Cents (labels every 2 … 12 st, the axis is a fixed −36 … +12 st) and Scale (0, −12, −24, −36); Harmonic
  numbers h1, h2, h4… With the grid **Off nothing is drawn**: the Red box's axis is a playback rate, not a pitch
  range, and Off means a free rate (decision 23).
- **(28) SAMPLING Gain per source** (guide §6, from Circles; owner: "do what the others do", 2026-12-24). A **Gain**
  slider under Source, -24 … +24 dB, step 0.1, double-click = default, one value per source (plugin state
  `recGain_<source id>`), applied before the meter and Start at, ramped over a block when it changes. Defaults: 0 dB
  for the inputs, **+14.1 dB** for "GrainBox output" and "Input + GrainBox output": the loss measured with the
  default boxes and master (sound "amiu", rms −14.0 dBFS; the recording of its output, −28.1 dBFS). With it the
  first resampling comes back at the sound's level (−14.0 → −14.0 dBFS).
  - The guide's check (sample the output four times in a row, within 1 dB) **does not hold in GrainBox, whatever the
    gain**: the grains read a narrow zone of the sound (Centre ± 3 %), so each pass's level is the level of what
    happens to be there in the last recording. Measured (3 runs of 4 passes, default Gain): −14.0, −11.6, −26.2,
    −28.2 / −14.0, −11.6, −9.7, −10.4 dBFS. Without the gain the sound fell 14, 26, 28, 18 dB per pass and was
    silent by the third. Normalising each recording to −1 dBFS peak was tried (not kept): within 1.3 dB over four
    passes; it is not what the other apps do.
- **(29) Full screen** (guide §3 / §12, from Circles; owner, 2026-12-24). "Full Screen" after Hide Panel (hidden when the
  bar has no room), keys V and F11 in and out (a held key's repeat is ignored until it is released): only the field,
  the top bar and the panel hidden (Help, toasts, menus and keys go on). Esc closes the help first, then leaves full
  screen without stopping (decision 35). A toast on entering; "Exit Full Screen" at the top right while
  the pointer is within 60 px of the top and no button is down (a press on the button itself keeps it). Not saved.
  The Standalone uses the guide's `templates/standalone/` (`FullScreen.h/.cpp`, `MaximiseButton.h`, the window's
  destructor in `StandaloneApp.cpp`, from Slicer): on Linux it asks the window manager for
  `_NET_WM_STATE_FULLSCREEN` before JUCE's kiosk mode, since kiosk mode alone left KWin's panel on top
  (1920 x 1036); the maximise bounds are not recorded meanwhile, the keyboard focus goes back to the editor after
  maximising (V did not work after it), and a window closed in full screen stores its normal position. In a plugin
  the field fills the plugin's window. `templates/scripts/full-screen-check.sh` passes with KWin and openbox
  (full = 1920 x 1080 with FULLSCREEN and no panel; back = 1288 x 854 at 319,116; saved 319,116).
- **(30) Cards that fold; SESSIONS and SETTINGS** (guide §3 "Cards that fold", §5; from Circles; owner, 2026-12-24).
  The last cards are SAMPLING, SESSIONS, SETTINGS. A click anywhere on a title line folds or opens it (an 8 px
  triangle before the title; the panel takes the click, the line's parts let it through). Closed: SAMPLING keeps its
  meter and READY / WAITING / REC badge; SESSIONS a badge with the session's name (no `.json`, cut with … past 26
  characters), "None selected" or "No sessions", hidden while open. **SETTINGS has no badge**: GrainBox's pitch grids
  are per space in the SPACE card (decision 23), so there is no scale or grid to show there. The first time SAMPLING
  and SESSIONS are closed and SETTINGS open; then as left, in the plugin state (`openSampling`, `openSessions`,
  `openSettings`), not in sessions; reset to default does not change them. R samples with the card closed and does
  not open it. `new session` stays in SESSIONS (row 2, left); `reset to default` is the last row of SETTINGS, on the
  right. With every card open the panel still fits at 1280 x 820.
- **(31) Background image, one per space** (guide §3 SETTINGS 4 "Background image", from Circles; owner, 2026-12-24:
  "one per space", like the background colour, decision 24). A picture of the user's behind a half of the field: a
  score, a graphic score, a map or a photo to play over; only seen, never controls the sound. SETTINGS rows act on the
  active space: **Image A / B** (`Load Image` or the file's name, cut with …; `×` removes it), and with an image
  **Amount** (0 … 100 %, starts at 35 %, double-click 35 %) and **Fit** (Stretch default | Crop). A PNG / JPG dropped
  on a half is that half's image (one per drop). Drawn once into the field's cached layer (colour, image, guides; the
  layer is now at the display's scale), clipped to its half, under the guides; `G` hides the guides, not the image;
  seen in full screen. **Linked, not copied** (guide §3, since 25 Dec 2026; `ixi/look/BackImage.h`): sessions and the plugin
  state have `image: { path, name, amount, fit }` per space, found as the samples are (its path, else next to the
  session file). Read and scaled in the background. Not there: the plain colour, a red toast with its name, the link
  stays. Sessions with a copy inside (`data`) still open and are written back as they were; plugin states that kept
  the copies apart (`images`, by id) too. An unreadable file: a red toast, the image there stays. The pictures inside a
  dropped folder (covers) are not taken. `reset to default` and `new session` remove both (owner, 25 Dec 2026: "Seguir
  la guía"; it used to keep them). `new session` also puts every setting back to default (colours, grids, guides, grain
  marks, master Vol), as SHELL and SpinDrum (owner, the same day: "todas iguales en new session").
- **(32) Presets** (guide §5): 1 Calm, 2 Rhythm, 3 Melody, 4 Extreme, inside the app (`presets/`, written by
  `scripts/make-presets.py`). They have no `samples`, so each space keeps its sound and its image; a space with no sound
  takes the other one's or the first of the library. With nothing loaded the toast says so, and the next sound loaded
  goes to both spaces. Output under 0 dBFS also with a full-scale saw in both spaces.
- **(33) Seven more scales and the real Pelog** (guide's `PitchGrid.h`): new ones after the old nine, whose order and
  tuning do not change. `dsp/RateGrid.h` goes note by note (`forEachScaleNote`), because Pelog lies between semitones:
  the lines, the drag, the arrows and the sound come from the same notes (engine test, every scale). Compared with the
  version before, the nine old scales give exactly the same rates. **Automation of Scale recorded in a DAW** may pick
  another scale: hosts keep it as 0 ... 1, now over 16 choices. Say it in the next release's notes.
- **(34) The keyboard and the panel** (guide §10): with real clicks (xdotool), a click on a title, a label or a switch of
  the panel gave the keyboard to the Sample menu and the arrows stopped moving the boxes. Now the panel, its viewport
  and its content do not take it (`setMouseClickGrabsKeyboardFocus (false)`); a menu clicked on purpose does.
  After Esc no component had the keyboard and the arrows and Space did nothing until a click: Esc now gives it to the editor.
- **(35) Esc never stops the sound** (guide §3; owner, 26 Dec 2026: pressed by mistake it would silence a concert). Each
  press does one thing, the first that applies: cancels a drag on the field (the boxes go back where they were; after a
  frame, the selection there was), closes the help, leaves a text box, leaves full screen, clears the selection, or
  nothing. A held Esc does only the first, also after closing a menu. Stopping is Play / Stop and Space.
- **(36) Panel and Full Screen are icons without text** (guide §3; owner, 26 Dec 2026), `setPanelButton` and
  `setFullScreenButton` of `IxiUiKit.h`, 32 px each. Full Screen still hides where the bar has no room, in narrower windows than before.
- **(37) The right button opens the menu of the half** (guide §3; owner, 26 Dec 2026; it switched the space On / Off).
  "Space A": turn off / turn on, import sound…, sound ▸, copy sound to space B, copy all to space B, stop / play. No reverse:
  GrainBox has none (a rate below 0 plays backwards). Dragged to the other half it copies the sound, with Shift all.
  - `copy sound`: the sample and its region. `copy all`: also the ten boxes and the pitch grid, because here the boxes
    are the settings of the space, not its place (OK'd by the owner). The other space keeps its On / Off,
    its background colour and its image. Without a sound, `copy all` leaves the other space's sound as it is.
  - Double-click = On / Off only when both clicks are on the background: on a box it would silence a space by mistake.
- **(38) A limiter at the output** (guide §6; owner, 26 Dec 2026), `ixi/source/Limiter.h`: after Vol, before the meters, Rec WAV and what
  SAMPLING takes from the output. A host parameter ("Limiter", the last one, on by default) with its switch in SETTINGS and an amber
  label with what it takes off. 3 ms of latency, told to the host, the same with it off. In sessions `limiter` (absent = on).
- **(39) What is not a number does not reach the engine** (guide §10): the processor keeps the last good value of each parameter; 0 Hz counts as 44100.
- **(40) A recording ends when the sample rate changes** (guide §6), SAMPLING and Rec WAV: what there was is saved, and a red toast says it.
- **(41) The top bar in narrow windows** (guide §3): the buttons always stay; the L/R peaks go first, then the value of Vol, then the engine
  badge. Before, under some 1100 px the title and the logo were covered and Full Screen was hidden.
- **(42) A sound inside the app** (guide §4; the owner chose `amiu` and confirmed that it may be distributed, 29 Dec 2026):
  `plugin/Resources/amiu.aif`, as binary data. The first time (no saved state; a new plugin instance) it is in both spaces, stopped. A sample
  like any other: once deleted it does not come back, and a state from before does not get it. Sessions write it as `builtin:amiu`. Both spaces
  have a sound from the start, so the first one loaded goes only to the space chosen (it used to go to both).
- **(43) Cards that move, and all of them fold** (guide §3; owner, 29 Dec 2026, for every app), `ixi/ui/CardStack.h`: a small bar at the top centre of
  each card drags it, a double-click on it folds the card, Esc cancels the drag. SPACE folds too: closed, its badge says the space and its sound
  ("B · amiu"). The order (`cardOrder`, only when it is not the app's) and `openSpace` are in the plugin state, not in the sessions. `reset to default`
  brings back the order and what is open the first time (before, it did not touch the folds: decision 30); `new session` leaves the panel as it is.
- **(44) Save with sounds** (guide §5; owner, 1 Jan 2027, for every app), `ixi/session/SessionPackage.h`: one `<name>.ixisession` with the session, the
  sounds and the images. `builtin:amiu` stays a link: it is in the app. A sound is looked for by its name only when its file is not there: recordings are
  called rec-001.wav in every computer, and a session from another one would have played the rec-001 of this one.
- **Errors in red, 5 s** (guide's `Toast.h`): every message says whether it is an error (`Model::notifyToast (text, isError)`,
  `SessionStore::messageIsError`). Files not loaded are listed with the reason.
- **Sliders pixel by pixel** (guide §3): SAMPLING Gain and Start at and the image's Amount have no step; the numbers next
  to them are still rounded. None of the three is a host parameter.

## Checklist of shared features (guide §12)

| Feature | Here |
|---|---|
| Working rules, branches, "sube" / "mergea", CI on demand | used (`CLAUDE.md`, `.github/workflows/build.yml` from SpinDrum / the template) |
| Project setup (JUCE 9.0.6, formats, codes, GPL, version in the UI) | used |
| Palette, fonts, buttons, cards, no bold in the panel | used (`IxiUiKit.h`) |
| Top bar | used; the engine badge shows CPU % and grains in use |
| Side panel in cards, scroll, Hide Panel | used; SAMPLING, SESSIONS, SETTINGS fold (decision 30) |
| Full screen (V, F11) | used (decision 29) |
| Background image (Image, Amount, Fit; dropped; linked in the session) | **adapted** (decision 31): one per space |
| Presets | used (decision 32) |
| Field is the whole window, normalised positions | used; **adapted**: the field is split in two halves A | B (decision 2); positions are normalised per half; no distances, so no height units |
| Toasts | used |
| ConfirmButton "Sure?" | used (delete, delete all, new session, reset to default) |
| Help overlay | used (also holds the colour legend, decision 12) |
| Keyboard | used (decision 18); Del does nothing (fixed boxes); right-click = menu of the space (decision 37) |
| Trigger feedback (flash + ring) | **adapted**: grains are not items started by the user; the grain marks on the waveform are the feedback (decision 11) |
| Selection mark | used, as guide §3 |
| Sample library row, chooser filters in both cases | used |
| Several selected items take a new sound | **not applicable**: boxes have no sound; a space's Sample menu sets that space's sound |
| Region (Start / End) | used (`ixi/ui/RegionEditor.h`, as Lauki), one per space (decision 10) |
| Pitch grid | **adapted** (decision 23): one per space, on the Red box's linear rate axis; no Vertical Pitch Range (the axis is −2 … +2); no numbered references with the grid Off (decision 27) |
| SETTINGS card | used: Session rows, Background (**adapted**: one swatch per space, decision 24), Hide Guides, Grain marks switch; no pitch range; the Grid row is in the SPACE card (per space) |
| Sessions | used |
| Standalone (Options, maximise, start size, reopens with its state) | used |
| JACK on Linux | used |
| Motion on the audio thread, no allocations, fades, loading off the audio thread | used (grains, reverb, fades) |
| SAMPLING card and optional input bus | used (decision 14); Gain per source, output default +14.1 dB (decision 28) |
| Plugin state from host threads (TimedMessageLock) | used |
| MIDI | declared, unused (decision 15) |
| Tests (engine, plugin, host, pluginval, example session) | used, plus an ASan + UBSan run of the tests (owner) |
| Packaging, releases, README layout, screenshot | used |
| Web prototype | not used |

## Notes for the guide

(Things in the guide that failed or were missing while building GrainBox; to be brought to ixi-juce-guide.)

- Porting a **SuperCollider** app: the program is plain source (`.sc` / `.rtf` text) inside the app bundle — no
  decompiling. A `.sit` (StuffIt) archive opens with `unar` / `lsar` (Ubuntu package `unar`). A compiled
  `.scsyndef` (SynthDef file, version 1) is easy to parse and gives the constants of one real run (e.g. the
  `rand` values drawn when the SynthDef was built) and shows multichannel expansion as it really happened. The
  UGens' exact behaviour comes from SuperCollider's `server/plugins/*.cpp` (raw.githubusercontent.com is
  reachable from the sessions).
- **ASan + UBSan run of the tests** (the owner asked for it; no script in the guide): `scripts/asan-build.sh` builds
  the engine, plugin and host tests with `-fsanitize=address,undefined -fno-sanitize-recover=undefined`
  (RelWithDebInfo, `-O1`, IPO off, as `tsan-build.sh`) and runs them. JUCE 9.0.6's **LV2 host** (only the test host
  uses it) reads an uninitialised `bool` (`juce_LV2PluginFormat.cpp`, `ConfiguredEditorComponent::resizingSelf`,
  when the plugin's UI asks for a resize while it is being built): UBSan stops the host test there. The script
  compiles the host test's `juce_audio_processors.cpp` again with `-fno-sanitize=bool`; the plugin keeps every
  check. Worth a script in the guide's templates and a line in §10.
- **Boxes as host parameters** (decision 16): a custom `NormalisableRange` whose `convertFrom0to1` /
  `convertTo0to1` are the original's warp makes the parameter's normalised value equal the box coordinate, so a
  box is moved with `setValueNotifyingHost (coordinate)` between `beginChangeGesture` / `endChangeGesture` (one
  gesture per drag, opened on the first movement) and the field just reads `getValue()`. Could go to the guide
  for apps whose field positions are parameters.
- **Synthetic mouse drags in the plugin tests**: a `mouseDrag` that checks
  `ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown()` (StockSynth) ends the drag at once when the
  tests send synthetic events; trust the event in `mouseDrag` and catch a lost mouse-up in the timer instead, so
  the tests can drag boxes and frames for real.
- **Design consistency review** (owner, 2026-12-17; `docs/DESIGN-REVIEW.md`): building every app's `main` here and
  opening them in the same Xvfb gave screenshots that compare like with like; the main gap is two look systems
  (Lauki and SonicPen do not use `IxiUiKit.h`: smaller fonts and bold in the panel). The guide lacks a precise look
  spec (font and size per element, weights, metrics, card names and order) and a script for the side-by-side
  screenshot: both worth adding to the guide.
- **Shared look decisions** (decision 25), brought to the guide in this session: `IxiUiKit.h` gains `playIcon`,
  `stopIcon`, `panelIcon` and `LogoLink`; new template `templates/ui/RegionEditor.h` (Lauki's region as a
  reusable `RegionEditor` + `RegionSection`, with gesture callbacks for apps whose region is host parameters); the
  host test (`host_tests`) opens the editor, so run `ctest` under `scripts/run-gui-tests.sh` (without X it crashes
  in JUCE's XEmbed).
