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
    tooltips, drag label), the panel (SPACE with Region, SAMPLING, SETTINGS & SESSIONS), top bar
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

## Open

- Design consistency review (`docs/DESIGN-REVIEW.md`): the owner decides the proposals (§5); the fixes in other
  apps belong to their sessions, the look spec to the guide.
- The owner tries the Linux Standalone of v0.1.0 and gives feedback. Full build (three platforms) only on request:
  `gh api -X POST repos/enrike/GrainBox/actions/workflows/build.yml/dispatches -f ref=first-version`.
- Merge `first-version` only when the owner says "mergea" (REST API, CLAUDE.md); then the v0.1.0 tag by the owner.
- Notes for the guide (in `docs/DECISIONS.md`) to be brought to ixi-juce-guide.
- Ideas left for later (not in v0.1.0): automatic motion of the boxes (decision 19), MIDI (decision 15).
