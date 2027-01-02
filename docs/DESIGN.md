# GrainBox — app structure (proposal, 2026-12-16)

How the original's two spaces, boxes and sound process (`docs/ORIGINAL.md`) fit in the common ixi app template
(ixi-juce-guide), organised as SpinDrum (the main reference) and StockSynth. Decisions already taken are in
`docs/DECISIONS.md` (numbers in brackets).

## 1. Project

- Same skeleton as SpinDrum / StockSynth: `CMakeLists.txt` (JUCE 9.0.6 FetchContent, C++17, Standalone + VST3 + LV2,
  AU on macOS, `JUCE_JACK=1` on Linux), `plugin/Source/` (`dsp/`, `ui/`, `ixi/` copied from the guide's templates),
  `plugin/Resources/` (ixi logo), `plugin/tests/`, `packaging/`, `scripts/`, `docs/`,
  `.github/workflows/build.yml` from SpinDrum / the guide.
- `PRODUCT_NAME "GrainBox"`, `BUNDLE_ID net.ixi-audio.grainbox`, `PLUGIN_MANUFACTURER_CODE Ixia`,
  `PLUGIN_CODE Grbx`, `LV2URI https://www.ixi-audio.net/plugins/grainbox`, `project(GrainBox VERSION 0.1.0)`.
- **Instrument** (15): `IS_SYNTH TRUE`, AU `aumu`, MIDI input declared and ignored; optional stereo input bus only for
  SAMPLING (enabled by default in the Standalone only, guide §6).
- License GPL-3.0-or-later. Tests generate synthetic sounds (20); nothing embedded in the binary (guide §4).

## 2. Geometry

- **The field** is the whole usable area of the window (everything but the top bar and the panel), **split in two
  halves side by side**: A on the left, B on the right, a 1 px separator (`#e2e8f0`) between them (2).
- A box's position is **normalised 0…1 in its own half** (x left → right, **y bottom → top**, as the original's
  envelope view). Its centre moves inside the half with a margin of half a box (7 px), so a box at 0 or 1 is fully
  visible. Boxes never leave their half; a dragged group is clamped box by box.
- No distances between objects carry meaning here, so no "height units": resizing the window only stretches the
  halves.
- The **waveform** of the space's region fills its half horizontally, between the centres of a box at X = 0 and at
  X = 1 (7 px from each edge): Blue X = 0 is the region's start, Blue X = 1 its end, so the Blue box sits exactly
  over the part of the sound the grains come from ("start: left, end: right", ReadMe).

## 3. Boxes and parameters

Ten boxes per space (3). **A box's position is its parameters' normalised values** (16): the APVTS parameter of a
used axis has a range whose normalised 0…1 is exactly the box coordinate (custom `NormalisableRange` with the
original warp), so a host automation moves the box and dragging the box is a parameter gesture
(`beginChangeGesture / setValueNotifyingHost / endChangeGesture`). Unused axes (Red X, Blue Y, Green X) are
state. Parameter IDs per space `a_…` / `b_…`; names "A Grain Duration"…

Legend order (keys 1…0, Help; the original's colour info order), with the original index:

| Key | Box (orig. #) | Colour | X → parameter (ID), range | Y → parameter (ID), range |
|---|---|---|---|---|
| 1 | Orange (0) | `#ff8c00` | Grain duration (`dur`) **0.01 … 1.5 s exp** | Trigger rate (`trigRate`) 1 … 60 /s exp |
| 2 | Pale orange (5) | `#cd7800` α 122 | Duration random width (`durRandWidth`) 0 … 0.4 s | Duration random rate (`durRandFreq`) 0 … 10 Hz |
| 3 | Red (1) | `#e13436` | – | Rate (`rate`) −2 … +2 |
| 4 | Pale red (9) | `#cd3436` α 122 | Rate random width (`rateRandWidth`) 0 … 0.3 | Rate random rate (`rateRandFreq`) 0 … 10 Hz |
| 5 | Blue (2) | `#46649b` | Position (`centre`) 0 … 1 of the region | – |
| 6 | Pale blue (4) | `#46649b` α 122 | Position random width (`centreRandWidth`) 0 … 0.4 s | Position random rate (`centreRandFreq`) 0 … 10 Hz |
| 7 | Yellow (3) | `#eeee00` | Pan spread (`pan`) 0.01 … 1 | Amplitude (`amp`) 0 … 0.9 |
| 8 | Green (6) | `#469b64` | – | Reverb send (`revVol`) 0 … 0.3 |
| 9 | Violet (7) | `#7f418a` α 122 | Comb delay (`combDelay`) × 0.01 … 6 | Comb decay (`combDecay`) 0.01 … 10 s |
| 0 | Teal (8) | `#2e8b7f` α 122 | Allpass delay (`apDelay`) × 0.01 … 10 | Allpass decay (`apDecay`) 0.01 … 20 s |

Connections (dotted): Orange–Pale orange, Red–Pale red, Blue–Pale blue, Green–Violet, Green–Teal.

**Default layout** (the original's, random parts drawn once; Orange X moved so the grain is the original's 0.11 s
with the new range; Violet X so that the combs sit where the original's clipped ones did, §3.4):

| Box | A (x, y) | B (x, y) | Gives (A) |
|---|---|---|---|
| Orange | 0.48, 0.50 | 0.48, 0.50 | 0.111 s, 7.75 /s |
| Pale orange | 0.05, 0.17 | 0.05, 0.30 | 0.02 s, 1.7 Hz |
| Red | 0.33, 0.75 | 0.40, 0.75 | rate 1 |
| Pale red | 0.10, 0.20 | 0.10, 0.18 | 0.03, 2 Hz |
| Blue | 0.35, 0.20 | 0.70, 0.20 | 35 % of the region |
| Pale blue | 0.03, 0.25 | 0.03, 0.18 | 0.012 s, 2.5 Hz |
| Yellow | 0.40, 0.45 | 0.40, 0.42 | spread 0.41, amp 0.405 |
| Green | 0.50, 0.10 | 0.50, 0.10 | send 0.03 |
| Violet | 0.20, 0.15 | 0.20, 0.13 | × 1.21, 1.51 s |
| Teal | 0.30, 0.10 | 0.30, 0.10 | × 3.01, 2.01 s |

## 4. Engine (`dsp/GrainEngine`, no JUCE GUI, audio thread)

Everything that sounds runs on the audio thread (guide §6), with no allocations there: it works with the editor
closed and when rendering offline. Two `GrainSpace`s, summed into the master.

- **Inputs per space**, written by the message thread as atomics (the APVTS raw values): the 17 parameters, region
  start / end, On / Off; the sample through the guide's spin-lock + graveyard (mono float buffer + its sample rate).
- **Trigger**: a phase accumulator, `phase += trigRate / SR` each sample; a grain starts when it wraps
  (sample-accurate, as `Impulse.ar`).
- **Random modulation** (as `TRand` + `Impulse.kr`): three sample-and-hold generators (duration, rate, position),
  each with its own phase at its rate; on each tick a new uniform value in −width … +width. Rate 0 keeps the last
  value (the original's "fires once"); a seeded random generator per space (repeatable tests).
- **Grain start** (all values fixed for the grain's life, as `TGrains`):
  - `dur' = max(0.01 s, dur + rDur)` (fixes §6.5), length `floor(dur' × SR)` samples;
  - `rate' = rate + rRate` (may cross 0 → silence / backwards, by design);
  - centre `c = regionStart + centre × regionLen + rPos` (seconds), read start `c − 0.5 × len × rate'`, step
    `rate' × fileSR / SR`, position **wrapped inside the region** (guide: grains wrap in the region);
  - pan `p = uniform(−pan, +pan)`, gains `amp × cos(q·π/2)`, `amp × sin(q·π/2)` with `q = p × 0.5 + 0.5` (the
    TGrains law, 0.707 each at the centre);
  - envelope **sin²** over the grain (Hann), as TGrains;
  - **cubic Hermite** interpolation (as Lauki; the original was linear).
- **Pool**: 128 grains per space; when full, a new grain is not started (17). Grains in use are counted for the badge.
- **Reverb per space** (9), on the mono send `(L + R) × revVol`:
  - 4 parallel combs (SC `CombL` form: output = delayed value, write `in + g × delayed`, `g = 0.001^(delay/decay)`),
    delays `{0.038685, 0.053236, 0.082242, 0.081810} × combDelay`, linear interpolation, **max 0.6 s** (the whole box
    range is usable; fixes §6.6);
  - then 2 × 4 allpasses in series (SC `AllpassN` form), L delays `{0.004886, 0.025630, 0.023824, 0.048287}`,
    R delays `{0.008809, 0.016636, 0.033615, 0.013965}` × `apDelay`, decay `apDecay`, **interpolated** (fixes §6.7),
    max 0.6 s;
  - DC blocker on the result (the original's `LeakDC` 0.995 at 44.1 kHz; same cut-off at any sample rate);
  - reverb controls smoothed (50 ms) so dragging Violet / Teal / Green glides.
- **Output**: `L = grainsL + revL`, `R = grainsR + revR` — true stereo (fixes §6.1).
- **On / Off per space** (13): Off = no new grains and a 30 ms fade of the space's output, then the space is reset
  (grains and reverb cleared); On starts it again.
- **Play / Stop** (`play` parameter): Stop fades the whole output in 30 ms (guide §6) and resets both spaces; Play
  starts triggering.
- **Master**: Vol in dB (−60 … +6, default 0), L/R peak meters (dBFS, red above 0), Rec WAV; a limiter after Vol (decision 38); CPU load
  (`AudioProcessLoadMeasurer`) and grains in use for the badge.
- **Grain events for the UI**: each new grain pushes `{space, position 0…1 in the region, duration, amp}` into a
  lock-free FIFO (dropped if full); the field drains it to draw the marks.

## 5. Model (`Model`, message thread) and UI

`Model` as SpinDrum's: state and logic, owned by the processor (survives closing the editor).

- Boxes: positions (the parameters + the 3 unused axes), selection (both spaces), active space, group drag with
  per-box clamping, nudge.
- Sample library (loading on a thread pool), the sample of each space, regions; delete / delete all as the guide
  (a space whose sample is deleted takes the next one, or none).
- SAMPLING (`SampleRecorder` from SpinDrum / Lauki): a recording goes into the library and becomes the **active
  space's** sound. Gain per source before the meter and Start at (decision 28). Sessions (`SessionStore` template), toasts.

**Top bar** (template): GrainBox + v0.1.0 + the ixi logo, which is the link to the site (guide §3); **Play / Stop** (Space); master box (badge
"CPU 12 % · 24 grains", L/R meters, Vol); Rec WAV; Help; the panel button and the full screen button (V / F11, only the field; decision 29), icons without text (decision 36).

**Field** (`ui/FieldComponent`), per half:
- background colour (setting, default white); with guides on (G): the faint waveform of the region (slate 300,
  centred, full width), the space letter and sound name at the top left ("A · ice.wav"), a placeholder "Drop a
  sound here or use Load Sample(s)" when the space has none, and a grey veil + "Off" when the space is off; the
  active space's letter in blue (with the guides hidden, a 2 px blue line on top of the active half); the grey
  veil + "Off" shows with or without guides (it is state, not a guide);
- the grain marks (switch "Grain marks", default on): a thin vertical line per grain at its read position, in the
  Blue box's colour, alpha following the grain's envelope and amp, gone when the grain ends;
- the dotted connections, then the 10 boxes as 14 px squares filled with their colour (alpha as the original) and a
  1 px darker border; the guide's selection mark (blue frame 3 px out + white line); selected boxes on top;
- hover tooltip and, while dragging, the same text in a label next to the dragged box: "A Orange · Grain duration
  0.111 s · Trigger rate 7.75 /s" (unused axis left out);
- redraw 15 fps, 60 fps while dragging (guide).

**Mouse**: click a box = select it (and its space becomes active); Shift-click adds / removes; drag = move the
selection; drag on empty space = box selection (over both halves); click on empty space = deselect and make that
half active; double-click on the background = that space On / Off; right-click on a half = its menu, right-drag to the
other half = copy the sound (Shift: all) (decision 37); drop audio files on a half = load them into the library,
the first one becomes that space's sound.

**Keys** (18): Space, Esc, H / ?, G, R, arrows (0.01, Shift 0.05), Ctrl/Cmd+A, Tab, 1…9 / 0.

**Right panel cards**:
- **SPACE**: an A | B two-segment toggle (the active space; Tab); then for the active space: On / Off toggle; Sample
  menu; `Load Sample(s) | delete | delete all`; separator; `Region (Start / End)` with Full and In / Dur / Out (guide, `ixi/ui/RegionEditor.h`, as Lauki); separator; title `Pitch grid (Red box)` and
  the **Grid** row of the active space (decision 23): label, grid menu (92 px), scale menu.
- (The BOX card of v0.1.0 was removed: it repeated the field's tooltip and drag label, decision 12.)
- **SAMPLING** (guide, R), **SESSIONS** (the Session rows: combo, ×, Save, Import; new session, save with sounds) and **SETTINGS**
  (Background with two swatches A | B (decision 24) | Hide Guides (G); Image A / B with Amount and Fit, the active
  space's background picture (decision 31); Grain marks on / off; reset to default, the
  last row on the right). Every card folds with a click on its title line (decision 30), and moves with
  the bar at its top centre (decision 43).

**Help**: The idea · Get started · The two spaces · The boxes (the full legend with what each axis does, ReadMe
wording) · Sounds and regions · Sampling · Settings & top bar · Shortcuts · about (GPL, ixi audio, "grainBox 0.1
Beta, ixi software, 2004, SuperCollider 3").

## 6. Sessions

Guide §5: JSON with `"app": "GrainBox"`, schema 1, the library (`samples: [{path, name}]`), and per space
`{sample, on, clip: {start, end}, boxes: [{x, y} × 10], backgroundColor, pitchGrid, scale}` (legend order, by
name; grid and scale by id as the other apps: `"scale"`, `"minpenta"`), plus `grainMarks`, `masterVol`, `limiter`. A v0.1.0
session's top-level `backgroundColor` goes to both halves. Name `grainbox-<sample of A>-<date>.json`. Switching never starts or stops play; the
boxes jump to their new places (the parameters follow).
- `save with sounds`: the same session and its files in one `<name>.ixisession` (decision 44).
- A space's background image is linked: `image: { path, name, amount, fit }` (decision 31). A session without the `samples`
  key (a preset) keeps each space's sound and image (decision 32).
- `new session`: keeps the library; boxes back to the default layout, regions to the whole sound, every setting back to default
  (as `reset to default`), no background images; no session selected; does not touch play.
- `reset to default`: settings back to default (backgrounds, grain marks, pitch grids Off / Minor pentatonic, master
  Vol, spaces On); keeps the boxes,
  the samples and the list; does not touch play.

## 7. Tests (as SpinDrum / StockSynth)

- **Engine** at 44.1 / 48 / 96 kHz, synthetic sounds: grains per second = trigger rate; grain length = duration and
  never below 0.01 s; sin² envelope; rate 1 reads the sound at its own speed (also with a file at another sample
  rate), rate −1 backwards, rate 0 silent; position wraps inside the region; pan law (spread 0 → centre, 0.707);
  pool limit 128 (drops); random generators hold at rate 0 and are repeatable with a seed; comb and allpass delays
  where expected (impulse response) over the whole box range; **true stereo** (a grain panned hard left gives
  nothing on the right: regression for §6.1); stop / off fades (30 ms, no click); output independent of the block
  size.
- **Mapping**: box ↔ parameter round trip; range ends equal the original's (§2.2) except the grain duration;
  default layout values as §3.
- **Plugin**: processor + editor (Xvfb), sessions round trip, state save / restore, keys and mouse (selection across
  both halves, group drag clamped per half, nudge, Tab, 1…0), editor and Help snapshots, panel fits at the default
  size (3 % margin).
- **Host**: the built VST3 and LV2 in a JUCE host (guide template), state across formats, sample-rate changes from
  the host thread. pluginval in CI.
- The test binaries also run built with **ASan + UBSan** (owner).

## 8. Order of work (v0.1.0, branch `first-version`)

1. Skeleton from the templates and SpinDrum (CMake, CI, standalone, look, toast, sessions, scripts, CLAUDE.md) +
   empty editor; build here.
2. Engine + engine tests.
3. Model + field (both spaces drawn and played, mouse and keys).
4. Panel cards, sessions, sampling, Help.
5. Plugin and host tests, ASan + UBSan run, screenshot, README (Slicer's shape), STATUS; screenshots to the owner.
