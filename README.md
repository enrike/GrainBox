# GrainBox (JUCE / C++)

**GrainBox** is a granular instrument by [ixi audio](https://www.ixi-audio.net): two grain spaces, side by side,
each cutting its own sound into short grains and playing many of them at once through its own reverb. In each space
ten coloured boxes set how: where a box is (left / right and bottom / top) sets one or two values of the grains, so
playing it is moving boxes while the texture changes.

![GrainBox: the two grain spaces A and B with their boxes and waveforms on the left, the panel on the right (space, sampling, sessions, settings)](docs/screenshot.png)

It is a new version of an ixi audio classic. grainBox was first made by ixi software in 2004 with SuperCollider 3;
this is a native rewrite of its two spaces and its sound process in C++ with [JUCE](https://juce.com), with the user
interface of the other ixi audio apps ([Slicer](https://github.com/enrike/slicer), [Lauki](https://github.com/enrike/Lauki),
[SpinDrum](https://github.com/enrike/SpinDrum), [StockSynth](https://github.com/enrike/StockSynth)). It runs as a
standalone app and as a VST3 / LV2 / AU plugin inside a DAW, on Windows, macOS and Linux.

### How it works

- **Two spaces.** The field is split in two halves, **A** and **B**. Each plays its own sound (or a region of it)
  with its own ten boxes and reverb; both sound together. Click a half or press Tab to make it the active space;
  double-click its background to switch that space on or off; right-click it for its menu (sound, copy to the other
  space, stop / play), or drag with the right button to the other half to copy its sound (Shift: everything).
- **Boxes.** Orange: grain duration | grains per second. Red: rate (playback speed, −2…+2, backwards below 0).
  Blue: where in the sound the grains come from (the waveform under the boxes is the sound, start on the left).
  Yellow: pan spread | amplitude. Green: reverb send. Violet and Teal: the reverb's comb and allpass delays and
  decays. The pale boxes vary the duration, the rate and the position at random (width | how often). Click
  selects, drag moves (the selected boxes move together), keys 1…9, 0 select a box of the active space.
- **Pitch grid** (one per space): the Red box can stick to the cent marks, the notes of a scale or a harmonic series;
  with Scale and Harmonic every grain plays on the grid (root = the sample's own pitch).
  Sixteen scales, among them Pelog with its real tuning.
- **Grain marks**: every grain draws a thin line on the waveform where it reads the sound.
- **Play / Stop** (Space) in the top bar: GrainBox starts stopped, the first time with a sound of its own (`amiu`, from
  the 2004 grainBox) in both spaces.
- **Sessions** store both spaces (boxes, sounds, regions, On / Off, grid, colour), the settings and the list of samples; you can
  switch between them while playing. Four presets (1 Calm, 2 Rhythm, 3 Melody, 4 Extreme) are in the menu from the start:
  they keep your sounds. **save with sounds** puts a session, its sounds and its images in one `.ixisession` file, to keep it or
  take it to another computer.
- **Background image** (one per space): a score, a graphic score, a map or a photo behind the boxes, to play over it.
  Sessions link the file, as they do with the samples.
- **Sampling** records an audio input, GrainBox's own output or both into a new sample (up to 1 minute), which is
  added to the library and given to the active space. **Start at** waits for the sound before recording.
- **Rec WAV** records what you hear to a WAV file. In a DAW every box axis, the regions, On / Off, the grids, Play and the
  master volume are automatable parameters: automating a parameter moves its box.

Press **Help** in the app for the full description of every control and the shortcuts.

| Platform | Formats |
|----------|---------|
| Windows (x64) | Standalone (.exe), VST3, LV2 |
| macOS 10.13+ | Standalone (.app), VST3, AU, LV2 (universal arm64 + x86_64) |
| Linux (x86_64, glibc 2.35+) | Standalone (ALSA / JACK), VST3, LV2 |

## Download

Tagged versions are published under *Releases* (`GrainBox-vX.Y.Z-<Linux|macOS|Windows>.zip`); test builds are
under *Actions* → run → *Artifacts*. Each package has the folders `Standalone/`, `VST3/`, `LV2/` (and `AU/` on
macOS), plus this README and the license.

## Install

GrainBox is an instrument: put it on an instrument track and rescan plugins in your DAW. It plays by itself (no
MIDI needed): press Play in its window (or automate its Play parameter).

- **Linux:** run `Standalone/GrainBox` (if it does not start after downloading from *Actions*, make it
  executable: `chmod +x Standalone/GrainBox`). Copy `VST3/GrainBox.vst3` to `~/.vst3/` and `LV2/GrainBox.lv2` to
  `~/.lv2/` (or `/usr/lib/vst3/`, `/usr/lib/lv2/` for all users).
- **Windows:** run `Standalone/GrainBox.exe`. Copy `VST3/GrainBox.vst3` to `C:\Program Files\Common Files\VST3\`
  and `LV2/GrainBox.lv2` to `%APPDATA%\LV2\`. The files are not signed: SmartScreen may warn the first time
  (*More info* → *Run anyway*).
- **macOS:** drag `Standalone/GrainBox.app` to `/Applications`, copy `VST3/GrainBox.vst3` to
  `~/Library/Audio/Plug-Ins/VST3/`, `AU/GrainBox.component` to `~/Library/Audio/Plug-Ins/Components/` (Logic,
  GarageBand…) and `LV2/GrainBox.lv2` to `~/Library/Audio/Plug-Ins/LV2/`. The builds are not notarized yet, so
  macOS says it "cannot be opened" or "is damaged", and a DAW may fail to load the plugins (Logic reports the AU
  as failing validation): remove the download quarantine once, in Terminal, then rescan the plugins (in Logic:
  *Plug-in Manager → Reset & Rescan Selection*):
  `xattr -dr com.apple.quarantine /Applications/GrainBox.app ~/Library/Audio/Plug-Ins/VST3/GrainBox.vst3 ~/Library/Audio/Plug-Ins/Components/GrainBox.component ~/Library/Audio/Plug-Ins/LV2/GrainBox.lv2`

## Building

Requirements: CMake ≥ 3.22, a C++17 compiler (VS 2022, Xcode 14+, GCC 11+ / Clang 14+).
JUCE 9.0.6 is downloaded automatically. To use your own checkout: `-DJUCE_DIR=/path/to/JUCE`.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
```

Results end up in `build/GrainBox_artefacts/Release/{Standalone,VST3,AU,LV2}`.
For a universal macOS build add `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"`.

On Linux, install first:

```bash
sudo apt install libasound2-dev libjack-jackd2-dev libx11-dev libxext-dev libxinerama-dev libxrandr-dev libxcursor-dev libxcomposite-dev libxrender-dev libxi-dev libfreetype-dev libfontconfig1-dev lv2-dev
```

Tests (engine at 44.1 / 48 / 96 kHz, processor + editor, sessions, plugin state, editor snapshots, and the built
VST3 / LV2 loaded by a test host):

```bash
ctest --test-dir build -C Release
scripts/run-gui-tests.sh ctest --test-dir build   # on a headless Linux box (needs xvfb and openbox)
scripts/asan-build.sh                              # the same tests built with ASan + UBSan (Linux)
```

## Building on GitHub (Windows / macOS / Linux)

`.github/workflows/build.yml` (tab **Actions**; the binaries are under **Artifacts** of each run) builds only
when needed: a push to a work branch builds the Linux Standalone; `v*` tags and manual runs ("Run workflow")
build every format on the three platforms and run the tests and pluginval on each. Pushes to
`main`, pull requests and documentation-only changes build nothing.

To publish a **Release** with one zip per platform (Standalone, VST3, LV2 and AU on macOS, plus `LICENSE` and
this README), create a tag `vX.Y.Z` on `main` (equal to the version in `CMakeLists.txt`), either on the web
("Draft a new release") or from a terminal:

```bash
git tag v0.1.0 origin/main
git push origin v0.1.0
```

The binaries are not code-signed: on macOS run `xattr -dr com.apple.quarantine <file>` (or right-click > Open)
the first time (see Install).

## Code structure

| File | Contents |
|------|----------|
| `plugin/Source/dsp/GrainEngine.*` | Audio engine (audio thread, no JUCE): two grain spaces, TGrains-style grains (sin² envelope, cubic interpolation, wrap in the region), random modulation, the original's comb + allpass reverb per space, fades |
| `plugin/Source/dsp/RateGrid.h` | The ixi pitch grid (`ixi/snippets/PitchGrid.h`) on the Red box's rate axis |
| `plugin/Source/Model.*` | State and logic on the message thread: boxes (= host parameters), selection, active space, sample library, regions, sessions, sampling |
| `plugin/Source/PluginProcessor.*` | Parameters, plugin state, Rec WAV, CPU load |
| `plugin/Source/SampleRecorder.*` | SAMPLING recorder (into `Music/GrainBox/recordings/rec-NNN.wav`), same as the other ixi apps |
| `plugin/Source/PluginEditor.*` | Layout, keyboard, file dialogs, drag and drop |
| `plugin/Source/ui/FieldComponent.*` | The field: the two halves, waveforms, grain marks, boxes and their connections, selection, tooltips |
| `plugin/Source/ui/InspectorComponent.*` | Right panel: SPACE (with the Region and the pitch grid) / SAMPLING / SESSIONS / SETTINGS (with the background image) |
| `plugin/Source/ui/TopBar.*`, `ui/HelpOverlay.*` | Top bar (Play / Stop, CPU and grains, meters, Vol, Rec WAV) and the help |
| `plugin/Source/StandaloneApp.cpp` | Custom standalone app: Options only has the audio settings; on Linux JACK when a server runs, with the system's default sound card until the user chooses |
| `plugin/Source/ixi/` | Shared parts from [ixi-juce-guide](https://github.com/enrike/ixi-juce-guide) (look, background image, sessions, pitch grid and scales, toasts, region editor, standalone window), copied unchanged |
| `presets/`, `scripts/make-presets.py` | The four presets and the script that writes them |
| `plugin/tests/` | Engine tests, processor + editor tests, VST3 / LV2 test host; `data/amiu.aif` and `data/hole.aif` are two of the original's demo sounds |
| `docs/` | `ORIGINAL.md` (analysis of the SuperCollider app), `DESIGN.md`, `DECISIONS.md`, `STATUS.md` (read first), `macos-signing.md` |

## Differences from the original

* The SuperCollider window is not ported: the panel, top bar, sessions, sampling and help follow the other ixi
  audio apps. The two grain spaces become the two halves of the field, which fill the window; the boxes keep the
  original's colours, places and connections.
* **Sound**: the same grains (TGrains: sin² envelope, equal-power pan, at most a 1.5 s grain) and the same reverb
  (four combs and two chains of four allpasses with the original's delay times), with cubic interpolation, up to
  128 grains per space and true stereo output. The grain duration goes down to 0.01 s (the original stopped at
  0.1 s). A **region** per space and a **master volume** in dB.
* **Bugs of the original fixed**: the right channel carried both channels; the sound did not match the boxes until
  each was touched; the random start position; the position range after opening a file; random offsets crossing
  the limits (clicks); most of the comb delay range did nothing; the allpass delays clicked when moved; opened
  files missing from the menu; buffers never freed; recordings overwriting earlier ones; and the others listed in
  `docs/ORIGINAL.md` §6.
* **Keys**: Space plays / stops, Tab switches the space, 1…9 / 0 select a box, arrows move it, G guides, R = Sampling,
  H help, Esc one step back (cancels a drag, closes the help, leaves full screen, clears the selection; it never stops the sound).
* Runs as a plugin: the grains sound on the audio thread, also with the editor closed and when rendering offline,
  and the DAW project saves the boxes, the regions and the sample paths.

Before distributing, review `COMPANY_NAME`, `BUNDLE_ID`, `PLUGIN_MANUFACTURER_CODE` / `PLUGIN_CODE` and `LV2URI`
in `CMakeLists.txt`.

## License

Copyright (C) 2026 ixi audio (www.ixi-audio.net)

GrainBox is free software: you can redistribute it and/or modify it under the terms of the
**GNU General Public License** as published by the Free Software Foundation, either
**version 3** of the License, or (at your option) any later version. See [`LICENSE`](LICENSE).

GrainBox is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without
even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

Third-party code used by the builds keeps its own license:
JUCE 9 (AGPLv3 or commercial JUCE license — the AGPLv3 is compatible with the GPLv3),
the VST3 SDK (MIT), and the LV2 headers (ISC).
