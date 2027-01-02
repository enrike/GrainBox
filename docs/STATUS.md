# GrainBox — status

Native (JUCE) port of grainBox (ixi software, 2004, SuperCollider 3).

## History

- `main` (initial commit: README + LICENSE) and `first-version` are on GitHub. The branch build (Linux Standalone)
  passes: run 49982582997, artifact `GrainBox-first-version-Linux` (17083676477). The first run failed: the
  runner's GCC 11.4 (Ubuntu 22.04) needed `#include <cstddef>` in `dsp/GrainEngine.h`; checked here with `g++-11`
  (`apt install g++-11`, `-DCMAKE_CXX_COMPILER=g++-11`) before pushing again.
- Done: analysis of the original (`docs/ORIGINAL.md`), the owner's answers (`docs/DECISIONS.md`), the app structure
  (`docs/DESIGN.md`, approved), and **v0.1.0** on `first-version`:
  - engine (`dsp/GrainEngine`): two spaces, TGrains-style grains, random modulation, the original's reverb per
    space, fades, grain events for the UI;
  - model, processor, editor: the field in two halves (waveform, grain marks, boxes, connections, selection mark,
    tooltips, drag label), the panel (SPACE with Region, SAMPLING, SESSIONS, SETTINGS), top bar
    (Play / Stop, CPU and grains badge, meters, Vol, Rec WAV), Help, keys, drag and drop per half, sessions,
    plugin state;
  - tests: engine (44.1 / 48 / 96 kHz), plugin (processor + model + editor, keys, mouse, sessions, state,
    sampling, snapshots), host (VST3 + LV2), all passing here; also built with ASan + UBSan
    (`scripts/asan-build.sh`): no reports (JUCE's LV2 host, used only by the host test, needs one workaround,
    see the notes for the guide in `docs/DECISIONS.md`);
  - `amiu.aif` and `hole.aif` from the original in `plugin/tests/data/` (decision 20, owner's OK);
  - README in the shape of the other apps, `docs/screenshot.png`.
- Not tried yet: the CI full build (plugins, pluginval, macOS / Windows).
- The owner tried the Linux Standalone of v0.1.0 (2026-12-17) and asked for (done on `first-version`, pushed; branch
  build passes: run 49999405612, artifact `GrainBox-first-version-Linux` 17091400962):
  - the **BOX card removed** (decision 12);
  - a darker background to tell the spaces apart: **one swatch per space**, B slate 200 by default (decision 24);
  - the **pitch grid** of the other apps, **one per space**, on the Red box's rate axis (decision 23; Grid row in
    the SPACE card, lines on the half, every grain on the grid with Scale / Harmonic, engine + plugin tests);
  - a review of the **graphic design across all the apps** (fonts, bold, colours, sizes, spacing, names): done,
    `docs/DESIGN-REVIEW.md` (every app built and screenshot here); proposals waiting for the owner.

- The owner decided the design review (`docs/DESIGN-REVIEW.md` §6, decision 25); done here (local commit, not
  pushed): the ixi logo is the site link (no text link), Hide Panel with the panel icon, the Region as Lauki (new
  guide template `ixi/ui/RegionEditor.h`, plus `playIcon` / `stopIcon` / `panelIcon` / `LogoLink` in `IxiUiKit.h`),
  the empty Sample menu "— Choose or import audio —". Plugin tests, ctest (under Xvfb) and the g++-11 build pass.
  Pushed; branch build passes: run 50038954022, artifact `GrainBox-first-version-Linux` 17107228880.

- Merged into `main` (PR #1, 88ea9f5) after the full CI build passed (run 50044803918: Linux, macOS, Windows,
  pluginval) and ASan + UBSan here. Before tagging v0.1.0 the owner asked to fix the **Cents grid drawing** (on
  `next`): Lauki's ruler of ticks on the left at the marks the Red box lands on, labels every 1 / 2 / 3 / 6 / 12 st
  per octave, one rule (`centsStepAt`, 3 px) for the ruler and the snapping; snapshot `editor_cents.png` in the tests.

- **v0.1.0 released** (2026-12-17): https://github.com/enrike/GrainBox/releases/tag/v0.1.0, tag on `main` 5228a8e
  (after the Cents fix, PR #2), packages for Linux, macOS (unsigned) and Windows. The tag build's macOS job first
  found no GitHub runner (capacity) and was cancelled; re-running the failed jobs passed and made the Release.

- After v0.1.0 (on `next`, local): the robustness fixes from Slicer's code review (decision 26): host bypass =
  silence, output channels from the output bus, empty Rec WAV deleted, long / huge files refused and loaded in
  chunks, SAMPLING recorder safe before prepare, the guide's newer `IxiUiKit.h`; new robustness tests; ASan + UBSan
  and TSan runs.
- SAMPLING **Gain** per source (guide §6, decision 28): -24 … +24 dB, GrainBox output sources +14.1 dB by default (the
  measured loss), saved in the plugin state; tests for the defaults, the gain on the meter, the ramp and the state.
- **Full screen** (guide §3, decision 29): Full Screen button, V / F11, Esc leaves without stopping, Exit Full Screen
  near the top; the guide's `templates/standalone/` full screen in the Standalone (checked with KWin and openbox),
  the field fills the window in a plugin; tests.
- **Cards that fold** (guide §3 / §5, decision 30): SETTINGS & SESSIONS split into SESSIONS and SETTINGS; SAMPLING,
  SESSIONS and SETTINGS fold on their title line, kept in the plugin state; tests.
- **Background image** (guide §3, decision 31): one per space (Image A / B, Amount, Fit in SETTINGS; dropped on a
  half), a copy in the sessions, each image once in the plugin state; help; tests.

- **Guide: 5389f9e** (the guide commit GrainBox is up to date with, guide §1 "Stay in sync").

## Where it stands (2026-12-26) and the next step

- `main` (fcaa06f, PR #3, merged after the owner tried the Linux build) has, since v0.1.0: robustness fixes, decision 27, SAMPLING Gain, full screen, folding
  cards, background image per space, the common line in `CLAUDE.md`.
- and the branch `session-presets`, GrainBox in line with the guide:
  - the background image linked, not copied, in sessions and in the plugin state; what was saved before still opens
    (decision 31); `new session` removes it and puts every setting back to default, as the other apps;
  - `SessionStore.h`, `SessionRow.h`, `BackImage.h`, `PitchGrid.h`, `Toast.h`, `IxiUiKit.h` and `tsan-build.sh` identical to the templates;
  - the four presets (decision 32); seven more scales and the real Pelog (decision 33); errors in red, 5 s; sliders
    pixel by pixel; the panel does not take the keyboard, and the shortcuts work after Esc (decision 34);
  - tests for all of it, also with plugin states saved by v0.1.0 and by `next` (`plugin/tests/data/state_*.xml`).
- Checked here: engine (44.1 / 48 / 96 kHz), plugin and host tests, ASan + UBSan, TSan, the g++-11 build.
- **For the next release's notes**: automation of **Scale** recorded in a DAW may pick another scale (16 choices now, 9 before).
- Not done: the folding title lines are still GrainBox's own, not the template's `FoldHead` (they look and work the same).
- In `main` (PR #4, d2ae5cd; tried by the owner, 26 Dec 2026): Esc never stops the sound (decision 35, SYNC.md row 21), the panel
  and full screen buttons are icons (decision 36, row 22), the right button opens the menu of the half or copies it to the other
  one, double-click = On / Off (decision 37, rows 24 and 25), and the guide's new `RegionEditor.h` (row 20). Row 23 was already there.
- In `main` (PR #5, c02f44c; the owner said to merge it after the Linux build, 29 Dec 2026), SYNC.md rows 26 to 37: a sound inside the app (`amiu`, decision 42), the pending plugin state, the wheel over a slider, SAMPLING's race and
  held `R`, the limiter (decision 38), a recording and the sample rate (40), the system's sound card on Linux, `concurrency` in the CI, the AU
  signed, the macOS note in the Release, `SessionStore.h`; also NaN (39) and the top bar in narrow windows (41). Row 34 (Pitch Range) does not
  apply.
- In `main` (PR #6, bc07255), SYNC.md row 38: the guide's `enableMenu` and exact `Limiter.h` in place of GrainBox's own code. For the next version.
- In `main` (PR #7, 84f2d54), SYNC.md row 39: `Limiter.h`, whose label goes off in silence; `asan-build.sh` fails when a test fails.
- In `main` (PR #8, 0359128; merged on the owner's word, 2 Jan 2027), SYNC.md rows 40, 41, 46 and 47: the cards move and all fold (decision 43), save with sounds (44), a full disk is told and names
  with a dot are not cut (`SessionStore.h`), and the lines of `CLAUDE.md` about what to check and the effort. Rows 43, 44 and 45 do not apply.
  **Row 42 (`CleanReader.h`) is left out for now** (owner, 1 Jan 2027: "lo dejamos así"): measured here at 48 kHz, one core: the default 0.9 -> 1.7 % (rate 2), preset 4's dense space 1.1 -> 3.7 %,
  30 grains 2.2 -> 13.4 %, the most there can be (180 grains at rate 2) 8.9 -> 86 %. At rates up to 1 nothing changes.
- `reset to default`: the owner thinks it makes little sense now that `new session` does all it does (it only keeps the boxes);
  it is a question for every app (SYNC.md, to think about), nothing decided.
- The full build of `main` 0359128 passes (run 53262300816, 2 Jan 2027: Linux, macOS, Windows, tests, pluginval), the first since v0.1.0. Not tried: a real DAW.
- **v0.2.0** is in `main` (PR #9); its full build passed (run 53264615349, 2 Jan 2027). The owner made the tag and the Release the same day (tag build: run 53266014229).

## Open

- Design decisions (§6 of `docs/DESIGN-REVIEW.md`): written in the guide (merged: ixi-juce-guide PR #21, main e24aa7e); the other apps'
  sessions were told what to change (their replies are information for the owner).
- Notes for the guide (in `docs/DECISIONS.md`) to be brought to ixi-juce-guide.
- Ideas left for later (not in v0.1.0): automatic motion of the boxes (decision 19), MIDI (decision 15).
