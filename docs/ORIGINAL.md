# GrainBox (2004, SuperCollider 3) — analysis of the original

Source: `grainbox_mac_osx.sit` (StuffIt 5), given by the owner. It holds a stand-alone **SuperCollider 3**
application for Mac OS X (PowerPC) as ixi software distributed it: the SC language app renamed
`grainBox.app`, the `scsynth` server, the UGen plugins, a trimmed class library, a `sounds/` folder, compiled
synthdefs and a `Help/ReadMe.rtfd`. ReadMe: "**grainBox 0.1 Beta** — March 10th, 2004 — by ixi-software".
The original files are **not** in this repository.

Unlike the Director ports (SpinDrum, StockSynth) there is nothing to decompile: the program is **plain SuperCollider
source**, read as text (nothing was run):

| File in the archive | What it is |
|---|---|
| `neuz/gb.sc` (178 lines) | **The whole app**: SynthDef, window, the two box spaces, buttons. References `gb.sc:<line>`. |
| `SCClassLibrary/DefaultLibrary/Main.sc` | Startup: boots the local server (8 in / 8 out channels, `memSize` 8192) and runs `neuz/gb.sc`. |
| `SCClassLibrary/gob/Record.sc`, `gob/Alert.sc` | ixi helper classes: disk recorder (AIFF, 16-bit) and the "ixi Alert" dialog. |
| `synthdefs/granny.scsyndef` | The SynthDef as compiled on the author's machine: gives the **actual random reverb delay times** of one run (§3.4). |
| `Help/ReadMe.rtfd` (`TXT.rtf`, `grainBox.jpg`) | The ReadMe with the per-colour description and a **screenshot** of the app. |
| `sounds/amiu.aif`, `hole.aif`, `hurdy.aif`, `ice.aif` | The demo sounds: AIFF, **mono**, 16-bit, 44.1 kHz; 1.19 s, 1.99 s, 1.66 s, 2.19 s. |
| `SCClassLibrary/Common/…` | SC's own class library of 2004 (`ControlSpec`, `SCEnvelopeView`, `TGrains`…), read to pin down exact behaviour. |

Behaviour of the SC building blocks (`TGrains`, `CombL`, `AllpassN`, `TRand`, `Impulse`, `LeakDC`) comes from the
SuperCollider source code (`server/plugins/DelayUGens.cpp`, current `develop`; the 2004 PPC binary was not
disassembled, but `TGrains` has kept the same algorithm), and from the 2004 class library in the archive
(`ControlSpec.map`, warps, `TGrains` arguments).

A later rewrite exists as `XiiGrainBox` in **ixiQuarks** (SC 3.x, ~2007+, public in
`supercollider-quarks/downloaded-quarks`): same boxes, specs and colours, plus a start/stop button, a volume slider,
an output-bus menu per space and a buffer pool; its start values follow the boxes. Only skimmed, to compare; this
document is about the 2004 app.

---

## 1. The idea

A **two-channel granular synthesiser**: two independent "grain spaces" side by side, each granulating its own
**mono** sound. Instead of sliders, every space is a flat 2D surface with **10 coloured boxes**; dragging a box sets
one or two parameters of the granulator (X = horizontal, Y = vertical). The 10 boxes control **17 parameters**
(7 boxes control two, 3 boxes only one). Both spaces sound at once, all the time.

ReadMe, verbatim (the key sentences):

> grainBox is a two channel granular synthesis sound manipulator. It accepts mono sounds, which can be pitched,
> reverbed, triggered, panned, amplified, etc. according to various parametres controlled by the boxes. The idea was
> to try the 2 dimentional flat surface with boxes as parametre space for granular synthesis, rather than using
> sliders.
>
> The software has two grainbox spaces. They contain 10 boxes which control 17 parametres. Each box (apart from 3)
> control 2 parametres. And as usual: X is horizontal and Y is vertical.
>
> A few remarks here below (and a screenshot) but the best thing to do is to explore the bugger.

"Two channel" means **two voices** (spaces), not left/right.

---

## 2. Interface

### 2.1 The window (`gb.sc:23`, `:147–165`)

One window, **800 × 340 px**, not resizable in practice (all views at fixed pixel positions), title "grainBox"
pushed to the right with ~150 spaces. Brushed-metal look of Mac OS X 10.3 (see the screenshot).

| Element | Rect (x, y, w, h) | Notes |
|---|---|---|
| Space A (`SCEnvelopeView`) | 20, 20, 300, 250 | background white at alpha 155/255 (light grey over the metal) |
| Space B | 340, 20, 300, 250 | same; the focused view gets a darker frame (Cocoa focus ring) |
| `open` button, A / B | 20 / 340, 290, 44, 18 | lilac `(160,170,255,100)` |
| Sound-name text field, A / B | 74 / 394, 291, 100, 16 | centred; shows the file name (editable, no action) |
| Sound pop-up menu, A / B | 186 / 506, 292, 130, 18 | white |
| "CPU :" `nn` "%" | 710 / 748 / 768, 30 | server's average CPU, integer, refreshed every 1 s |
| "x = " + text field | 660 / 680, 54, field 100 × 18 | name of the parameter on X of the last box moved |
| "y = " + text field | 660 / 680, 80, field 100 × 18 | same for Y |
| `colour info` button | 680, 106, 100, 20 | opens the colour legend window (§2.6) |
| `record` / `stop` button | 680, 132, 100, 20 | two states; "stop" tinted red `(210,22,22,60)` (§3.7) |

### 2.2 The boxes (`gb.sc:29–128`)

Each space is an `SCEnvelopeView` with 10 nodes drawn as **8 × 8 px filled squares** (`drawRects`), no envelope
line between consecutive nodes, but **connection lines** between related boxes (solid, thin, black in the
screenshot). The **selected box is drawn white** (`selectionColor_(Color.white)`). Values are 0..1 on both axes,
**Y = 0 at the bottom**.

Mapping: SC `ControlSpec(min, max, warp, step).map(v)` = warp, then **rounded to a step of 0.01**. Warp `0` is
linear (`CurveWarp` with |curve| < 0.001 → `LinearWarp`); `\exponential` is `min × (max/min)^v`.

| # | Colour (RGBA 0–255) | ReadMe name | X → parameter | Y → parameter | Start X | Start Y |
|---|---|---|---|---|---|---|
| 0 | 255,140,0 | Orange | `dur` grain duration **0.1 … 1.5 s, exp** | `trigRate` grains/s **1 … 60 Hz, exp** | 0.02 | 0.50 |
| 1 | 225,52,54 | Red | – | `rate` playback rate **−2 … +2, lin** | 0.25 + rand 0.2 | 0.75 |
| 2 | 70,100,155 | Blue | `centerPos` **0 … sample length (s), lin** | – | 0.1 + rand 0.9 | 0.2 |
| 3 | 238,238,0 | Yellow | `pan` random pan width **0.01 … 1.0, lin** | `amp` grain amplitude **0 … 0.9, lin** | 0.4 | 0.4 + rand 0.1 |
| 4 | 70,100,155,**122** | AlphBlue | `cntrPosRandWidth` **0 … 0.4 s** | `cntrPosRandFreq` **0 … 10 Hz** | 0.03 | 0.1 + rand 0.3 |
| 5 | 205,120,0,**122** | AlphOrange | `durRandWidth` **0 … 0.4 s** | `durRandFreq` **0 … 10 Hz** | 0.05 | 0.1 + rand 0.3 |
| 6 | 70,155,100 | Green | – | `revVol` reverb send **0 … 0.3** | 0.5 | 0.1 |
| 7 | 127,65,138,**122** | AlphViolet | `delayTime` comb delay ×**0.01 … 6** | `decayTime` comb decay **0.01 … 10 s** | 0.76 | 0.1 + rand 0.1 |
| 8 | 46,139,127,**122** | "AlphBlue" (teal) | `aDelTime` allpass delay ×**0.01 … 10** | `aDecTime` allpass decay **0.01 … 20 s** | 0.3 | 0.1 |
| 9 | 205,52,54,**122** | AlphRed | `rateRandWidth` **0 … 0.3** | `rateRandFreq` **0 … 10 Hz** | 0.1 | 0.1 + rand 0.2 |

("rand x" = uniform 0…x, drawn separately for each space at every launch.) The ReadMe calls both #4 and #8
"AlphBlue"; #8 is the teal one.

**Connections** (`gb.sc:126–127`): Blue → AlphBlue (2–4), Orange → AlphOrange (0–5), Red → AlphRed (1–9),
Green → AlphViolet and teal (6–7, 6–8). Each "main" box is linked to the box that randomises it (Green to the two
reverb boxes). The lines are drawing only; boxes move independently.

Some reference values: X 0.5 on Orange = 0.39 s, Y 0.5 = 7.75 grains/s; Red Y 0.5 = rate 0 (silence), 0.75 = 1
(original pitch); Green Y 0.1 = 0.03.

### 2.3 What the user does (mouse)

- **Click and drag a box** anywhere inside its space (it stays inside 0..1). While dragging, the view's `action`
  sends the box's parameter(s) to that space's synth (`synth.set`) and writes the parameter names in the x / y
  fields. Unused axes (Red X, Blue Y, Green X) move the box but change nothing (field shows "-").
- One box at a time; no multiple selection, no box selection, no create / delete. Boxes may overlap.
- Ctrl-click would call the view's `metaAction` (none set).

### 2.4 Keyboard

The app defines **no keys**. What exists comes from SuperCollider itself:

- **Cmd-.** (SC "stop"): `Server.freeAll` → **all sound stops for good** (the synths are freed; the boxes then do
  nothing until the app is restarted).
- **Cmd-R** (SC "run"): runs `gb.sc` again → a **second window** with two new synths (on top of the old ones).
- In a focused space, ← / → step the view's selected index (inherited from `SCMultiSliderView`; not visible as such)
  and ↑ / ↓ change an unused "gap" property. Side effects, not features.

### 2.5 Sound choice per space (`gb.sc:129–146`)

- **Pop-up menu**: lists the **mono** files found in `sounds/` at startup (stereo ones are skipped silently).
  Picking one reads it into a new buffer, gives it to the space's synth and updates the length used by Blue X.
  Space A starts with the 1st mono file, space B with the 2nd (alphabetical: `amiu`, `hole`).
- **open**: Cocoa file dialog; a **stereo file is refused** with the ixi Alert *"sorry, grainBox does not like stereo
  files.  only mono please"* (buttons "ok then", "damn it"); a mono one replaces the space's sound. The file is not
  added to the pop-up menu. Cancel prints *"no sound sucker ! you cancelled"* to the post window.
- The text field shows the name; it can be typed into, with no effect.

### 2.6 Colour info (`gb.sc:157–179`)

A second window "colour info" (280 × 480, left of the main window, alpha fade-in that in practice happens at once):
10 rows of a 30 × 30 colour swatch + two lines, in this order (verbatim):

| Colour | Lines |
|---|---|
| Orange | x = grain duration · y = grain trigger rate |
| AlphOrange | x = rand width of duration · y = rand freq of duration |
| Red | x = - · y = pitch |
| AlphRed | x = rand width of pitch variation · y = rand freq of pitch change |
| Blue | x = centre position · y = - |
| AlphBlue | x = rand width of centre position · y = rand freq of centre position |
| Yellow | x = pan of grains · y = amplitude |
| Green | x = - · y = volume of reverb |
| AlphViolet | x = delay time of reverb · y = decay time of reverb |
| teal | x = allpass delay time · y = allpass decay time |

The x / y fields of the main window use short names: `grainDur`/`trigRate`, `-`/`pitch`, `centrePos`/`-`,
`grainPan`/`amplitude`, `rCentrWidth`/`rCentrFreq`, `rWidthDur`/`rFreqDur`, `-`/`reverbVol`,
`delTimeRev`/`decTimeRev`, `allpDelTime`/`allpDecTime`, `randWidthPitch`/`randFreqPitch`.

ReadMe text per colour (adds meaning): Orange Y "move the box up and it triggers faster. watch the cpu"; Red Y "By
default 1 (normal forwards) but it can go to 2 (double pitch) and -2 (double pitch backw). at 0 the sound is
inaudible"; Blue X "the position in the soundfile. it is layed out horizontally on the screen. start: left, end:
right"; Yellow X "left = no panning, right = full random panning"; Yellow Y "amplitude of the sound. the main
controller perhaps"; AlphViolet "Comb reverb … Size of room"; teal "Allpass … Size of room".

---

## 3. Sound process

### 3.1 Signal flow (SynthDef `granny`, `gb.sc:15–22`; one synth per space)

```
trigger  = Impulse.ar(trigRate)                                  // one grain per impulse
rate'    = rate      + TRand.kr(-rateRandWidth,    +rateRandWidth,    Impulse.kr(rateRandFreq))
centre'  = centerPos + TRand.kr(-cntrPosRandWidth, +cntrPosRandWidth, Impulse.kr(cntrPosRandFreq))
dur'     = dur       + TRand.kr(-durRandWidth,     +durRandWidth,     Impulse.kr(durRandFreq))
pan'     = WhiteNoise.kr * pan                                   // uniform in -pan … +pan
grains   = TGrains.ar(2, trigger, buffer, rate', centre', dur', pan', amp, interp: 2)   // stereo
rev      = Mix(grains) * revVol                                  // mono send
rev      = Σ k=1..4 CombL.ar(rev, 0.1, combBase[k] * delayTime, decayTime)
rev      = 4 × AllpassN.ar(rev, 0.15, [apBaseL[k], apBaseR[k]] * aDelTime, aDecTime)   // becomes stereo
out      = grains + LeakDC.ar(rev, 0.995)
Out.ar([0, 1], out)                                              // see §3.5: not what it looks like
```

Control-rate signals (`.kr`) update once per control block (64 samples).

### 3.2 TGrains (exact behaviour)

- A grain starts on every **rising edge** of the trigger (`Impulse.ar` → one per period, sample-accurate).
- Grain length in **output samples** = `max(4, floor(dur' × SR))`: a negative or tiny `dur'` gives a **4-sample
  grain** (a click, nearly silent).
- **Envelope: sin²** (Hann) over the grain, made with a recursive sine oscillator (`y1²`).
- Read position starts at `centre' × fileSR − 0.5 × length × rate'` and advances by `rate' × fileSR / SR` per
  sample, **wrapping around the whole buffer** (`sc_gloop`): positions before 0 or past the end wrap; negative rate
  plays backwards. **Linear interpolation** (`interp: 2`).
- Pan (2 channels): `p = clip(pan' × 0.5 + 0.5, 0, 1)`, gains `amp × cos(p·π/2)` and `amp × sin(p·π/2)`
  (equal power; centre = 0.707 each).
- At most **63 grains** at once per synth (`kMaxGrains` 64; a new grain is not started when `active + 1 ≥ 64`;
  the rest of that block's triggers are skipped). Orange at the top-right (60 Hz × 1.5 s = 90 grains) hits it.
- Parameters are **sampled when the grain starts** and fixed for its life.
- Only mono buffers sound (`bufChannels != 1` → grain skipped), hence the mono rule.

### 3.3 Random modulation

`TRand.kr(lo, hi, trig)`: holds a new uniform random value at each trigger. `Impulse.kr(freq)` with **freq 0
fires once at the start** and never again → the random offset is frozen (not zero). Width 0 → offset 0. The random
offsets are added to the box values: `dur'` can go **below 0** (→ 4-sample grains), `centre'` below 0 or past the
end (→ wraps), `rate'` across 0 (→ near-silent, then backwards).

### 3.4 Reverb

- **Mono send**: sum of both grain channels × `revVol` (Green Y, 0 … 0.3).
- **4 parallel `CombL`** (linear interpolation), max delay **0.1 s**, delay = `combBase[k] × delayTime`,
  decay `decayTime` (60 dB time; feedback = 0.001^(delay/decay)). `combBase[k] = 0.05 ± 0.04` random, **drawn once
  when the SynthDef is built** (each launch differs; both spaces share them). In the compiled `granny.scsyndef`:
  **0.038685, 0.053236, 0.082242, 0.081810 s**. The delay is **clipped to 0.1 s**, so with these values Violet X
  stops having any effect above `delayTime` ≈ 1.2–2.6, i.e. above ~0.2–0.43 of the box's X range (0.01 … 6).
- **4 `AllpassN` in series** (no interpolation), max delay **0.15 s**, decay `aDecTime`. The delay array of two
  values makes the chain **stereo** (two parallel chains, L and R). Bases: `0.050.rand` (L) and `0.051.rand` (R) per
  stage; in the compiled file L = **0.004886, 0.025630, 0.023824, 0.048287**, R = **0.008809, 0.016636, 0.033615,
  0.013965 s**. Clipped at 0.15 s (teal X above ×3.1 … ×30 depending on the stage).
- `LeakDC` (coef 0.995) on the reverb, then added to the dry grains.
- Default (`SynthDef` values): `revVol` 0.1, `delayTime` 4 (all combs at the 0.1 s limit), `decayTime` 6 s,
  `aDelTime` 1, `aDecTime` 1 s.

### 3.5 Output (and the channel bug)

`Out.ar([0, 1], out)` with a **stereo** `out` expands to `Out.ar(0, [L, R])` **and** `Out.ar(1, [L, R])`
(confirmed in the compiled synthdef: two `Out` UGens, each with both channels). Result on the server's buses:

| Bus | Gets |
|---|---|
| 0 (left) | L |
| 1 (right) | **L + R** |
| 2 (third output) | R |

So on a stereo interface the **right channel carries the left one too** (louder, image pulled right) and the pure
right signal goes to output 3. Both spaces add into the same buses. No master volume, no limiter: levels are
`amp` (≤ 0.9) × overlapping grains (up to 63) — it clips easily (the ReadMe says amplitude is "the main controller
perhaps").

### 3.6 Start values (synth vs boxes)

The synth starts with the `Synth.new` arguments and the SynthDef defaults, **not** with the box positions; a box's
parameters are sent only when that box is touched. So at launch the sound does not match the picture:

| Parameter | Sounds at start | Box position gives |
|---|---|---|
| `trigRate` / `dur` | 10 Hz / **0.05 s** | 7.75 Hz / 0.11 s (Orange 0.02, 0.5) |
| `rate` | 1 | 1 (Red Y 0.75) |
| `centerPos` | `sampleLen / rand(0…4)` (often **past the end**, wraps) | `X × sampleLen` |
| `pan` / `amp` | 0.4 / 0.4 | 0.41 / 0.36…0.45 |
| `cntrPosRandWidth` / `Freq` | 0.1 s / 10 Hz | 0.01 s / 1…4 Hz |
| `durRandWidth` / `Freq` | **0.1 s** / 10 Hz | 0.02 s / 1…4 Hz |
| `revVol` | 0.1 | 0.03 |
| `delayTime` / `decayTime` | 4 / 6 s | 4.56 / 1…2 s |
| `aDelTime` / `aDecTime` | 1 / 1 s | 3.01 / 2.01 s |
| `rateRandWidth` / `Freq` | 0.01 / 10 Hz | 0.03 / 1…3 Hz |

With `dur` 0.05 and `durRandWidth` 0.1 about a quarter of the grains at start have `dur' < 0` (4-sample clicks).
(The later ixiQuarks version starts with values that follow the boxes.)

### 3.7 Recording (`gb.sc:159–165`, `gob/Record.sc`)

`record` starts the ixi `Record` class on buses 0–1 → **AIFF, 16-bit, stereo** written to
`sounds/grainBoxFile_<n>.aif` (`n` from 0, +1 per recording, reset at every launch, so old files are
**overwritten**). `stop` closes the file. Because of §3.5 the file holds L and L+R. Disk streaming with a
32768-frame buffer.

### 3.8 Samples

Loaded whole into server buffers (`Buffer.read`); a new choice allocates a new buffer and **never frees** the old one.
The file's own sample rate is respected (`bufRateScale`). The Blue X range is the sound's length in seconds
(`sampleDurList`, updated by the pop-up, **not** by `open`).

---

## 4. Code index (`neuz/gb.sc`)

| Lines | What |
|---|---|
| 1–14 | Variables; list `sounds/`, keep mono files and their durations |
| 15–22 | `SynthDef(\granny)`: grains, random modulation, reverb, output |
| 23 | Main window 800 × 340 |
| 24–28 | Per space: random start position, buffer, `Synth.new` |
| 29–113 | Per space: `SCEnvelopeView`, look, and the `action` mapping box → parameters (§2.2) |
| 114–128 | Start positions, colours, connections |
| 129–146 | `open` button, name field, pop-up menu |
| 147–156 | CPU display, x / y fields |
| 157–165 | `colour info` and `record` buttons |
| 166–179 | Colour info window |

`Main.sc`: server options and auto-run on startup; Cmd-. = `Server.freeAll`.

---

## 5. SuperCollider limitations and a modern equivalent

| In 2004 | Why | Proposal |
|---|---|---|
| Two spaces, fixed 800 × 340 window, 300 × 250 boxes area | fixed pixel layout | the field is the whole window (guide §3); the two spaces share it (question 2) |
| `TGrains`: 63 grains per voice, later triggers dropped | fixed array in the UGen | grain pool on the audio thread (e.g. 128 per space), same rule or steal oldest; grains in use shown |
| Linear interpolation, sin² window | `interp: 2` | same window; cubic (Hermite) interpolation, as Lauki |
| Mono files only, stereo refused | `TGrains` reads mono buffers | accept any file: stereo mixed to mono (the grains are panned anyway) |
| `CombL` max 0.1 s / `AllpassN` max 0.15 s, no interpolation in the allpass | fixed SynthDef | same structure with larger maximum delays (whole X range useful) and interpolated, smoothed delay times (no zipper noise) |
| Random reverb delays per launch | `rand` at SynthDef build time | fixed set (the compiled ones of §3.4), the same every time |
| Control rate 64 samples for modulation | `.kr` | per-grain values at the grain start (as TGrains), smoothed controls |
| Parameter values rounded to 0.01 | `ControlSpec.step` | continuous values (rounding only for display) |
| Out bus bug, no master, no limiter | `Out.ar([0,1], stereo)` | true stereo out, master Vol in dB + meters (guide), optional soft limit |
| Record to `sounds/grainBoxFile_n.aif`, 16-bit, overwrites | `Record` class | Rec WAV of the top bar (guide: 24-bit stereo, never overwrites) |
| Sounds = files in `sounds/` at launch | folder scan | sample library (Load Sample(s), drag and drop), sessions (guide §5) |
| CPU % of the server | SC server | engine badge / CPU and grains in use |
| Colour info window, x / y text fields | Cocoa views | legend + selected box's parameters with **values** in the panel; Help |
| No stop except Cmd-. (and then no restart) | SC app | Play / Stop (Space) |
| Buffers never freed | `Buffer.read` per choice | library with background loading (guide §6) |

---

## 6. Bugs or oddities in the original (to decide: copy or fix)

1. **Right channel = L + R** (§3.5): the right output carries both channels, the pure right goes to output 3; the
   recording has the same fault.
2. **Start values do not match the boxes** (§3.6) until each box is touched.
3. **Random start position** `sampleLen / 4.0.rand` (`gb.sc:26`): divides by a random 0…4, so it is usually past
   the end of the sound (wraps), and can be huge. Probably meant `sampleLen * 1.0.rand` or `(sampleLen/4).rand`.
4. **`open` does not update the Blue X range**: after opening a file the centre position still spans the previous
   sound's length (`sampleInSec` is only set by the pop-up).
5. **Random offsets cross the limits**: `dur'` < 0 → 4-sample clicks; `rate'` around 0 → silence; `centre'` out of the
   sound → wraps to the other end (may be wanted).
6. **Reverb delay clipping** (§3.4): most of Violet X (and part of teal X) does nothing; the default `delayTime` 4
   already sits at the limit.
7. **AllpassN without interpolation**: moving teal X makes zipper noise / clicks.
8. **Red Y centre = silence** (rate 0); ReadMe says so ("at 0 the sound is inaudible"). By design, but half a box
   height from the default.
9. **Grain cap** of 63 per space: high trigger rate × long grains silently drops grains.
10. **Opened files are not added to the pop-up**, and the pop-up only knows the files present at launch.
11. **Buffers are never freed** (memory grows with every sound change).
12. **Recordings overwrite** the previous session's files (`fileNr` restarts at 0).
13. **Cmd-.** kills the synths with no way back; **Cmd-R** opens a second window and doubles the sound.
14. **Unused axes**: Red X, Blue Y and Green X move the box but do nothing.
15. **Same name for two colours** in the ReadMe (AlphBlue for #4 and #8).
16. The colour info button opens a new window at each click (and reuses the global `w`).
17. Rounding to 0.01 makes `centerPos` move in 10 ms steps and `dur` / `trigRate` in coarse steps at the low end
    (e.g. 0.1, 0.11 s; 1.00, 1.04 Hz).

---

## 7. Questions for the owner

1. **Material**: I have the 2004 Mac `.sit` (code, ReadMe, screenshot, 4 sounds). There is also the later
   ixiQuarks `XiiGrainBox` (start/stop, volume, output bus per space, buffer pool). Port the **2004 app** and take only
   ideas from the ixiQuarks one, or follow the ixiQuarks one where they differ? Anything else (designs, a web
   version)?
2. **Two spaces in one field**: the field is the whole window (guide), but the original has two spaces. Proposal:
   the field split into **two halves side by side** (A | B, a thin separator, same as the original's layout), each
   half a full-height space with its own sound. Alternatives: (b) one shared field with both sets of boxes (20 boxes,
   told apart by a mark), (c) a number of spaces chosen by the user (1–4), (d) one space shown at a time with A / B
   tabs. Which one?
3. **Boxes**: keep **10 fixed boxes per space**, original colours (with their alpha), original connections, no create
   / delete? Size: 8 px in the original; proposal 14 px (easier to grab), connections as thin dotted lines (guide)
   instead of solid black.
4. **Selection and moving** (guide §3): click selects a box (blue frame, guide; the original painted it white);
   Shift-click and box selection select several (also across both spaces?) and drag them together; arrows nudge the
   selection (Shift × 5). OK? Del does nothing (fixed boxes).
5. **Parameter ranges**: keep the original ranges and warps exactly (§2.2), or widen some now that CPU is cheap?
   Proposal: keep them all, but **grain duration down to 0.01 s** (the original box stops at 0.1 s, while its own
   default was 0.05) and continuous values (no 0.01 rounding).
6. **Pitch (Red Y)**: keep the original **rate −2 … +2, linear** (0 = silence in the middle, below = backwards)? Or
   semitones (e.g. ±24) with a separate "reverse"? The guide's **pitch Grid** (Off / Cents / Scale / Harmonic) only
   makes sense with semitones; proposal: keep the original rate axis and **no Grid** in v0.1.0 (write it down as an
   adaptation), or a Grid that snaps |rate| to scale ratios?
7. **Start values** (bug 2) and **start positions**: proposal: the sound always follows the boxes (from the start);
   default layout = the original's, with the random parts drawn once and then fixed (so `new session` / `reset to
   default` are reproducible), or drawn again each time as the original?
8. **Bugs of §6**: fix them all (true stereo out, Blue range per sound, reverb delays usable over the whole box,
   interpolated allpass, no clicks from negative durations — clamp to a minimum grain), or keep any on purpose?
9. **Reverb**: keep the original comb + allpass reverb **per space**, with the fixed delay set of the compiled
   synthdef (§3.4)? Or one shared reverb at the master?
10. **Sounds**: accept **stereo** files (mixed to mono) instead of refusing them? One **shared sample library**
    (Load Sample(s) / delete / delete all, guide §3) with a **Sample menu per space** (the original pop-up)?
    **Region (Start / Len)** per space (guide: every app on a sample) — Blue X then spans the region and grains
    wrap inside it. OK?
11. **Field drawing**: Blue X *is* the position in the sound ("start: left, end: right"). Proposal: draw each space's
    **waveform** faintly across its half, and show the **grains** being played (short marks at their read position,
    fading) — like a playhead for granular. Or keep the plain field with only the boxes?
12. **Info about the boxes**: replace the x / y fields and the colour info window with (a) a **BOX card** in the
    panel showing the selected box (colour, the X and Y parameter names and their **values** with units), (b) a
    tooltip on the field while hovering / dragging a box, (c) the colour legend in Help (and as a compact legend in
    the card). OK? Should the card also let you **type** a value?
13. **Play / Stop**: the original sounds as soon as it opens and has no stop. Proposal: Play / Stop button and Space
    (as Slicer / StockSynth), **starting stopped**; plus an **on / off per space** (or mute with right-click on its
    half)?
14. **Recording / sampling**: the original's `record` → the guide's **Rec WAV** (top bar). And the guide's
    **SAMPLING card (R)** (record input / output into the library), by default for apps with a library: include it
    in v0.1.0?
15. **Plugin type**: an **instrument** that makes sound by itself (as SpinDrum), optional input only for sampling?
    Or also an **effect** mode that granulates the live input? MIDI: nothing in v0.1.0 (MIDI declared, unused), or
    e.g. notes to transpose a space?
16. **Host parameters**: the boxes are moved only by the user, so they work as parameters. Proposal: expose each
    space's 17 parameters as host parameters (34 + master Vol), automated in the DAW and the boxes follow them;
    the box positions are those parameters. OK, or keep the boxes as state only?
17. **Grain limit and CPU**: pool of **128 grains per space** (original 63); when full, new grains are dropped (as
    TGrains) or the oldest is stolen? Show "CPU nn %" and grains in use in the top bar's engine badge?
18. **Keys** (the original has none): Space = Play / Stop, Esc = stop / close Help, H / ? = Help, G = guides,
    R = sampling, arrows = nudge, Ctrl/Cmd+A = select all (in the space under the mouse?), Tab = switch the active
    space, 1…0 = select box 1…10 of the active space? Anything else?
19. **Automatic motion**: the original has none. Leave it out of v0.1.0, or add e.g. a slow "drift" of the boxes
    (as StockSynth's Auto move)?
20. **Demo sample**: the four sounds of the distribution (`amiu`, `hole`, `hurdy`, `ice`: mono, 1.2–2.2 s,
    44.1 kHz). Put one or two in the repository for tests, screenshots and a demo session, or only synthetic test
    sounds? And the 2004 screenshot (`grainBox.jpg`) in `docs/` as history?
21. **Repository**: `enrike/GrainBox` is empty (no `main`). As StockSynth: when you say "sube", push an initial
    `main` with a short README + LICENSE, and the work branch on top? Or do you create `main` on GitHub?
22. **Name**: "GrainBox" (the repository) for the app, plugin and Help, rather than the original "grainBox"? Plugin
    code `Grbx`?
