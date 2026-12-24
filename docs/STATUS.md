# GrainBox — status

Native (JUCE) port of grainBox (ixi software, 2004, SuperCollider 3).

## Where we are (2026-12-17)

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

- **Guide: 3ed4656** (the guide commit GrainBox is up to date with, guide §1 "Stay in sync"). Sliders in a row 1 px
  apart (SAMPLING Gain / Start at); "The common line comes first" in `CLAUDE.md`. Not done yet: the presets
  (`session-presets`, with the guide's new `SessionStore.h` / `SessionRow.h`).

## Where it stands (2026-12-24) and the next step

- `next` holds, since v0.1.0: robustness fixes, decision 27, SAMPLING Gain, full screen (guide templates), folding
  cards, background image per space, sliders 1 px apart, the common line in `CLAUDE.md`. Everything is committed;
  tests, ASan + UBSan, TSan and the g++-11 build pass. Not merged into `main` yet.
- Waiting for the owner: whether `new session` keeps the background image (decision 31; the guide says it removes it).
- For the guide session (proposal, not sent yet): `templates/scripts/tsan-build.sh` does not find a JUCE target's
  binary (DECISIONS, "Notes for the guide").
- Next: after the owner merges `next`, a `session-presets` branch from `main`: copy the guide's `SessionStore.h` and
  `SessionRow.h` (guide 13a458d or later), drop `setResetShown`, keep each space's sound and image when a session has
  no `samples` / `image`, the four presets (guide §5 "Presets") and their tests; the owner listens to them before the merge.

## Open

- Design decisions (§6 of `docs/DESIGN-REVIEW.md`): written in the guide (merged: ixi-juce-guide PR #21, main e24aa7e); the other apps'
  sessions were told what to change (their replies are information for the owner).
- The owner tries the Linux Standalone of v0.1.0 and gives feedback. Full build (three platforms) only on request:
  `gh api -X POST repos/enrike/GrainBox/actions/workflows/build.yml/dispatches -f ref=first-version`.
- Merge `first-version` only when the owner says "mergea" (REST API, CLAUDE.md); then the v0.1.0 tag by the owner.
- Notes for the guide (in `docs/DECISIONS.md`) to be brought to ixi-juce-guide.
- Ideas left for later (not in v0.1.0): automatic motion of the boxes (decision 19), MIDI (decision 15).
