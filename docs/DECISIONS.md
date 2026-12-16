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
- **(6) Pitch**: the original **rate −2 … +2, linear** on Red Y (0 = silence, below = backwards). **No pitch Grid** in
  v0.1.0: an adaptation of the guide's Pitch grid item (there is no semitone axis).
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
- **(12) Box info**: a **BOX card** in the panel with the selected box (colour, X and Y parameter names and values
  with units) and a compact colour legend; a **tooltip** on the field while hovering or dragging a box; the full
  legend in Help. No typed values in v0.1.0 *(chosen in the session)*.
- **(13) Play / Stop**: button in the top bar and Space, as Slicer / StockSynth; **starts stopped**. Each space has
  its own **On / Off** (in its card; right-click on a half switches it too, the guide's right-click = mute).
- **(14) Recording**: the guide's **Rec WAV** (top bar) replaces `record`; the guide's **SAMPLING card (R)** is in
  v0.1.0.
- **(15) Plugin type**: **instrument** (as SpinDrum / StockSynth); optional audio input only for sampling; MIDI input
  declared and unused. No effect mode.
- **(16) Host parameters**: each space's 17 box parameters are host parameters (34), plus region start / end and
  On / Off per space, Play and master Vol. A box's position **is** its parameters' normalised values; the 3 unused
  axes (Red X, Blue Y, Green X) are state.
- **(17) Grains**: a pool of **128 grains per space** (the original had 63); when it is full, new grains are dropped
  (as `TGrains`). The top bar's engine badge shows **CPU %** and the **grains in use**.
- **(18) Keys**: Space = Play / Stop · Esc = close Help, otherwise stop · H / ? = Help · G = guides · R = sampling ·
  arrows = nudge the selection (Shift × 5) · Ctrl/Cmd+A = select all boxes of the active space · Tab = switch the
  active space · 1…9, 0 = select box 1…10 of the active space (legend order, `DESIGN.md` §5).
- **(19) Automatic motion**: none in v0.1.0.
- **(20) Demo sample**: the owner approved two of the original's demo sounds, `amiu.aif` and `hole.aif` (mono, 16-bit,
  44.1 kHz), as the test and screenshot sounds, in `plugin/tests/data/` as they are. Nothing is embedded in the
  binary; the 2004 screenshot stays out of `docs/`.
- **(21) Repository**: `main` starts with an initial commit holding a short README and the LICENSE (as StockSynth),
  pushed with the first "sube"; the work branches go on top of it.
- **(22) Name**: **GrainBox** (app, plugin, Help), plugin code `Grbx`.

## Checklist of shared features (guide §12)

| Feature | Here |
|---|---|
| Working rules, branches, "sube" / "mergea", CI on demand | used (`CLAUDE.md`, `.github/workflows/build.yml` from SpinDrum / the template) |
| Project setup (JUCE 9.0.6, formats, codes, GPL, version in the UI) | used |
| Palette, fonts, buttons, cards, no bold in the panel | used (`IxiUiKit.h`) |
| Top bar | used; the engine badge shows CPU % and grains in use |
| Side panel in cards, scroll, Hide Panel | used |
| Field is the whole window, normalised positions | used; **adapted**: the field is split in two halves A | B (decision 2); positions are normalised per half; no distances, so no height units |
| Toasts | used |
| ConfirmButton "Sure?" | used (delete, delete all, new session, reset to default) |
| Help overlay | used (also holds the colour legend, decision 12) |
| Keyboard | used (decision 18); Del does nothing (fixed boxes); right-click = space On / Off |
| Trigger feedback (flash + ring) | **adapted**: grains are not items started by the user; the grain marks on the waveform are the feedback (decision 11) |
| Selection mark | used, as guide §3 |
| Sample library row, chooser filters in both cases | used |
| Several selected items take a new sound | **not applicable**: boxes have no sound; a space's Sample menu sets that space's sound |
| Region (Start / Len) | used, one per space (decision 10) |
| Pitch grid | **left out** in v0.1.0 (decision 6: rate axis, no semitones) |
| SETTINGS card | used: Session rows, Background, Hide Guides, Grain marks switch; no pitch range / grid |
| Sessions | used |
| Standalone (Options, maximise, start size, reopens with its state) | used |
| JACK on Linux | used |
| Motion on the audio thread, no allocations, fades, loading off the audio thread | used (grains, reverb, fades) |
| SAMPLING card and optional input bus | used (decision 14) |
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
