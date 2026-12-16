# GrainBox — status

Native (JUCE) port of grainBox (ixi software, 2004, SuperCollider 3).

## Where we are (2026-12-16)

- Branch `first-version` (local only; nothing pushed yet). Local `main` holds the initial commit (README + LICENSE),
  to be pushed with the first "sube" (decision 21): push `main` first, then `first-version`.
- Done: analysis of the original (`docs/ORIGINAL.md`), the owner's answers (`docs/DECISIONS.md`), the app structure
  (`docs/DESIGN.md`, approved), and **v0.1.0** on `first-version`:
  - engine (`dsp/GrainEngine`): two spaces, TGrains-style grains, random modulation, the original's reverb per
    space, fades, grain events for the UI;
  - model, processor, editor: the field in two halves (waveform, grain marks, boxes, connections, selection mark,
    tooltips, drag label), the panel (SPACE with Region, BOX with legend, SAMPLING, SETTINGS & SESSIONS), top bar
    (Play / Stop, CPU and grains badge, meters, Vol, Rec WAV), Help, keys, drag and drop per half, sessions,
    plugin state;
  - tests: engine (44.1 / 48 / 96 kHz), plugin (processor + model + editor, keys, mouse, sessions, state,
    sampling, snapshots), host (VST3 + LV2), all passing here; also built with ASan + UBSan
    (`scripts/asan-build.sh`): no reports (JUCE's LV2 host, used only by the host test, needs one workaround,
    see the notes for the guide in `docs/DECISIONS.md`);
  - `amiu.aif` and `hole.aif` from the original in `plugin/tests/data/` (decision 20, owner's OK);
  - README in the shape of the other apps, `docs/screenshot.png`.
- Not tried yet: the CI (nothing pushed), pluginval (runs in the CI full build), macOS / Windows.

## Open

- The owner tries v0.1.0 (a branch push builds the Linux Standalone only; the full build on request or for a tag).
- Notes for the guide (in `docs/DECISIONS.md`) to be brought to ixi-juce-guide.
- Ideas left for later (not in v0.1.0): automatic motion of the boxes (decision 19), MIDI (decision 15).
