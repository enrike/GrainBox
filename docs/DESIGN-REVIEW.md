# Design consistency review of the ixi JUCE apps (2026-12-17)

Asked by the owner after trying GrainBox v0.1.0 ("hay que ser consistentes en todas las apps con el diseño gráfico:
colores, tipos, tamaños, espacios, nomenclatura"). Done from the GrainBox session: each app's `main` built here
(JUCE 9.0.6, Linux Standalone, Release) and opened with an empty `HOME` in the same Xvfb + openbox screen, so the
screenshots compare like with like. Apps and versions: Lauki 0.3.1, SonicPen 0.1.0, Slicer 0.3.2, SpinDrum 0.1.0,
StockSynth 0.1.0, GrainBox 0.1.0 + the `first-version` changes.

The reference is the guide (§3) and its `templates/look/IxiUiKit.h` (from Slicer). Fixes in other apps belong to
their own sessions; this file only lists what differs.

## 1. Two look systems (the main difference)

| | Lauki, SonicPen | Slicer, SpinDrum, StockSynth, GrainBox |
|---|---|---|
| Look code | own `LaukiLookAndFeel` / `SonicLookAndFeel` (SonicPen copied Lauki's) | `IxiUiKit.h` (Slicer's `UiKit.h` = the template) |
| Font sizes | `uiFont (size)` = JUCE height **without** the guide's `px × 1.18`: every text is ~15 % smaller | CSS px × 1.18 (guide §3) |
| Bold | **bold** buttons, card titles, OFF / ON toggles, tick-box labels, the top bar's L / R and Vol, field rulers | no bold in the panel; bold only the app name (and Help) — guide §3 |
| App name in the top bar | 14 height (smaller) | 14 px × 1.18 |

This is the "una es en negrita, la otra no" the owner saw. **Proposal**: Lauki and SonicPen move to `IxiUiKit.h`
(fonts, buttons, toggles, headings, badges, LookAndFeel), so the six apps share one file. It changes every text of
those two apps (sizes and weight), so their panels need relaying out (more height per row) and new screenshots.

## 2. Top bar

- **SonicPen has no site link** (`www.ixi-audio.net`) after the version (guide §3: name + version + site + logo).
- Play button: Slicer / StockSynth / GrainBox "▶ Play" (icon, not bold); SonicPen "Play" bold, no icon, plus
  "Start" and a Loop switch inside a framed group.
- Spacing between name, version and site differs (Slicer's version and site sit closer to the name).
- Hide Panel: only Slicer has an icon in it.
- Engine badge: grey pill everywhere ("idle", "0 voices", "0 boxes", "CPU 0 % · 0 grains") except Slicer's amber
  "suspended".

## 3. Panel structure and names

| Item | Lauki | SonicPen | Slicer | SpinDrum | StockSynth | GrainBox | Guide |
|---|---|---|---|---|---|---|---|
| Settings card title | SETTINGS & SESSIONS | **SETTINGS** | **SETTINGS** | SETTINGS & SESSIONS | SETTINGS & SESSIONS | SETTINGS & SESSIONS | SETTINGS & SESSIONS |
| Order in it | Session, pitch, Background \| Guides, switches | Session only | Session, pitch, Background \| Guides | Session only | **Background \| Guides, Info tooltip, Session** | Session, Background \| Guides, Grain marks | Session first, then pitch, Background \| Guides, switches |
| Pitch range + Grid | in SETTINGS | own PITCH card (Scale + Key, no Grid menu) | in SETTINGS | in **GENERAL** | in **SOUND** | Grid only, in SPACE (per space) | in SETTINGS |
| Pitch range label / value | Vertical Pitch Range, `-12 → +12 st` | – | Vertical Pitch Range, `-12 → +12 st` | **Pitch Range**, `-24 to +24 st` | **Pitch Range**, `-24 to +24 st` | (none: rate axis) | Vertical Pitch Range, `-12 → +12 st` |
| Background swatch | hex shown | – | no hex | hex shown | hex shown | no hex (A \| B swatches) | Lauki shows it, optional |
| Region | **Start / End**, Full button, `Dur:` | – | Start / Len, `Len:` | **Start / End**, Full button, `--` labels | – | Start / Len, `Len:` | Start / Len, `Len:` (double-click resets) |
| Sample menu, empty | "— Choose or import audio —" | – | "— No samples loaded —" (no Sample label) | "No samples" | "No samples" | "No samples" | not specified |
| Load Sample(s) | text | – | icon + text | text | text | text | text |

## 4. Smaller things

- Sub-sections inside a card: Slicer uses upper-case headings (SCRAMBLE, CONTROL NODES & AXIS LOCK); Lauki,
  SpinDrum and GrainBox use a sentence-case label ("Region (Start / Len)", "Pitch grid (Red box)").
- Status pills next to a toggle row ("RETRIGGER OFF", "LOOP ON") only in Lauki.
- OFF / ON colour per switch: green (state), blue (settings), dark (Lauki's Pad animation) — the guide allows a
  colour per switch but does not say which kind gets which.
- Panel width: 290…350 (Lauki), 300…340 (SonicPen), 300…350 (the rest).
- Default Background: white everywhere but SpinDrum (`#dde1e7`) and GrainBox B (`#e2e8f0`), both on purpose.
- Already the same everywhere: palette values, card shape (white, 4 px radius, `#cfd4dc` border, 6 px gap, 8 px
  padding), separators, the Session rows (layout and words), delete / delete all, SAMPLING card, the meters.

## 5. Proposals for the owner

1. Lauki and SonicPen move to `IxiUiKit.h` (section 1).
2. One name and place: **SETTINGS & SESSIONS**, Session rows first (Slicer, SonicPen: rename; StockSynth: reorder).
3. Pitch range + Grid: decide one place (SETTINGS, as the guide; or a PITCH card), one label (Vertical Pitch Range)
   and one value format (`-12 → +12 st`); apps that keep them elsewhere write why in their DECISIONS.
4. Region: Start / Len with the `Len:` label and double-click reset everywhere (Lauki, SpinDrum change).
5. Empty Sample menu text, the hex next to the Background swatch, icons in buttons (Load, Hide Panel, Play): pick
   one each and write it in the guide.
6. SonicPen: add the site link.
7. The guide gets a "look spec" table (fonts and sizes per element, weights, metrics, names) and a script that builds
   this side-by-side screenshot, to run before each release.

## 6. The owner's decisions (2026-12-17)

1. Lauki and SonicPen follow the guide's look (`IxiUiKit.h`).
2. No `www.ixi-audio.net` text link: the ixi logo is the link (`ixi::ui::LogoLink`), in every app.
3. Hide Panel: the panel icon and the text ("Hide Panel" / "Show Panel"), as Slicer, in every app.
4. SonicPen's Play button as the other apps (blue "Play" with the triangle, green "Stop" with the square).
5. Slicer and SonicPen: card title **SETTINGS & SESSIONS**; StockSynth as the guide (Session rows first).
6. Label **Pitch Range** in every app, value format `-12 to +12 st`, default ±12.
7. Region: every app as Lauki (`templates/ui/RegionEditor.h`).
8. Pitch Range and Grid in SETTINGS in every app except GrainBox (two spaces: one grid per space in SPACE).
   SonicPen keeps its own PITCH card too (Scale, Key, low note, octaves: a note mapping; owner, later the same day).
9. Empty Sample menu: "— Choose or import audio —". No hex next to the Background swatch. Load Sample(s) without an
   icon.
