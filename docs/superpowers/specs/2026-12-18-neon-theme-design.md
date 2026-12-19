# Neon theme — design

Date: 2026-12-18 · Status: approved (brainstorming, 2026-12-18) · Feature: BMS-43

The second theme from `docs/designs/themes-hud-neon-glass.png` (row 2: Neon, with 1, 2 and 3–4 battery
layouts), built on the HUD work merged to `main` (5cf825c). Glass follows later as its own feature.

## Decisions made with the user

- Build approach 1: a theme interface, Neon in its own files, smooth (anti-aliased) embedded fonts.
- Animation: a subtle pulse on USB only (see [Pulse](#pulse)).
- Battery colours follow the shared rule already used by HUD (`view::socLevel`): green at 50 % and up, amber
  below 50 %, red on any alert, grey when waiting or stale.
- **All themes:** a good Bluetooth signal (−75 dBm or stronger) is **blue** instead of green; fair stays
  amber, poor stays red. The WiFi icon keeps green / amber / red. (Classic draws no BT signal colour.)
- The status header is the same on every Neon screen as on HUD (clock, WiFi colour, device battery, `M`,
  `NO SD`; `NET` on the overview, the state on a battery view). The design's "BANK // 2" title is not used.
- Capacity and BT signal appear on the Neon single view only.
- Settings page 1 → Theme cycles HUD → Neon → Classic; `config.ini` `[display] theme = hud | neon | classic`,
  default `hud`.
- The build stops for the user once the Neon demo sheet shows every layout (after plan task 5, before the
  pulse), so the user can adjust the look.

## Architecture

### Theme interface

`src/ui/ThemeRenderer.h` (the name `Theme.h` is taken by Classic's colour constants):

```cpp
class ThemeRenderer {
 public:
  virtual ~ThemeRenderer() = default;
  virtual const Palette& palette() const = 0;   // shared menu screens
  virtual int contentTop() const = 0;           // first content row
  virtual int contentBottom() const = 0;        // first row below the content
  virtual void drawHeader(lgfx::LovyanGFX& g, const Model& m) const = 0;
  virtual void drawView(lgfx::LovyanGFX& g, std::vector<Hit>& hits, const Model& m) const = 0;
  virtual void drawButtonBar(lgfx::LovyanGFX& g, const Model& m) const = 0;
  // Draws the setup-hotspot banner and adds the hit that blocks taps under it.
  virtual void drawPortalBanner(lgfx::LovyanGFX& g, std::vector<Hit>& hits, const Model& m) const = 0;
  virtual bool animates() const { return false; }
};
```

- HUD and Neon each implement it (`HudRenderer`, `NeonRenderer`), forwarding to their namespace functions.
- Classic implements it through a small adapter that is a friend of `Ui` and calls its existing private
  screens (`drawStatus`, `drawHome`, `drawDetail`, `drawClassicPortalBanner`); Classic has no button bar.
- `Ui::render` picks the renderer from `settings->display.theme` and makes one call per part, replacing
  the four `if (hudTheme)` branches. The shared menus keep drawing through `Ui` with the renderer's palette
  and content area.
- This refactor changes no pixels: HUD and Classic screenshots before and after must be identical (except
  the BT colour, below).

### Shared helpers

Text, number and segment helpers that both themes need move from `hud` into a shared `ui::chrome`
namespace (`src/ui/Chrome.h/.cpp`; planned as `ui::draw` in `Draw.h`, which was never made) only when Neon
needs them; HUD keeps its own visual widgets. `Chrome.h` also holds the status header and button bar both
themes draw.

New pure code in `src/core` (unit-tested on the Mac):

- `src/core/Color565.h/.cpp`: `uint16_t blend565(uint16_t from, uint16_t to, int t255)` (linear per channel,
  t = 0 gives `from`, 255 gives `to`), used for glow halos and the pulse.
- `view::pulseLevel(uint32_t ms)`: a 0..255 triangle wave with a 1000 ms period (0 at 0 ms, 255 at 500 ms).
- `view::shouldAnimate(bool themeAnimates, bool onUsb, bool screenFull, bool onBatteryView, bool visibleCharging)`:
  true only when all five hold.
- `view::stateWord(Look, const AlertState&)` → `CHARGING`, `DISCHARGING`, `IDLE`, the alert label (`LOW`,
  `CELL`, `TEMP`, `ALERT`, `NO REPLY`), `NO LINK`, `WAITING` (the 2-battery pills).
- `view::pillText(Look, const AlertState&, const Estimate&, uint32_t ageS, bool hasReading)` → the single-view
  pill strings, `stateWord` plus a detail: `CHARGING · FULL IN 3H 05M`, `CHARGING · FULL`, `DISCHARGING · LEFT 6H 10M`, `IDLE`, `LOW`,
  `CELL`, `TEMP`, `ALERT`, `NO REPLY`, `NO LINK · 12 MIN AGO`, `NO LINK · NO READING`, `WAITING`. A charging
  or discharging battery with an unknown estimate shows just `CHARGING` / `DISCHARGING`; the glyph is drawn
  by the theme. Durations upper-case, as `view::durationText` (`3H 05M`, `>99H`).
- `Settings`: `ThemeId { Hud, Neon, Classic }`, `themeName` "neon", parse `neon`; unknown values still fall
  back to `hud`. `nextTheme(ThemeId)` gives Hud → Neon → Classic → Hud.
- BT colour: themes map `view::bleSignal()` Good to their blue; `view::wifiSignal()` Good stays green.

### Neon files

- `src/ui/Neon.h` — palette, fonts, layout constants, declarations.
- `src/ui/NeonChrome.cpp` — header, button bar, portal banner, menu palette.
- `src/ui/NeonViews.cpp` — the overview for 0, 1, 2 and 3–4 batteries, the single view, the cells page.
- `src/ui/NeonWidgets.cpp` — battery icons (vertical, horizontal, mini), pills, glow text, synthwave floor.
- `src/ui/fonts/` — generated smooth-font arrays (committed, so the build needs no Python).

### Palette (RGB → RGB565)

| Name | Hex | RGB565 | Use |
|---|---|---|---|
| kBg | #0A0612 | 0x0822 | background |
| kPanel | #150B22 | 0x1044 | menu buttons, list rows |
| kMagenta | #FF2BD6 | 0xF95A | titles, MODE, bar line, menu outlines |
| kMagentaDim | #5C1450 | 0x58AA | floor grid, magenta halos |
| kText | #F4EEFF | 0xF77F | values |
| kLabel | #B8A6D9 | 0xBD3B | labels, units |
| kGreen | #39FF88 | 0x3FF1 | battery ≥ 50 %, WiFi good, cells in range |
| kAmber | #FFC233 | 0xFE06 | battery < 50 %, fair signal |
| kRed | #FF3B5C | 0xF9CB | alerts, poor signal, cells out of range |
| kGrey | #6E6382 | 0x6B10 | no link, waiting, unknown |
| kBlue | #4DA3FF | 0x4D1F | BT signal good |
| kTrack | #1E1030 | 0x1886 | unlit battery segments |

HUD adds `kBlue = 0x4D1F` (#4DA3FF) for its BT good colour.

### Fonts

Smooth VLW fonts, generated by `tools/make_vlw.py` (Pillow) from open-licence originals kept in
`tools/fonts/` with their OFL licence text, and emitted as `const uint8_t[]` arrays in `src/ui/fonts/`.
Each is parsed into its own `lgfx::VLWfont` object on first use (lazily, in `src/ui/NeonFonts.cpp`; nothing
loads at start-up) and selected with `setFont`. A font that fails to load falls back to `fonts::AsciiFont8x16`;
the `fonts` console command prints `fallback` for it.

| Font | Source | Pixel size | Glyphs | Use |
|---|---|---|---|---|
| kTitle | Orbitron Bold (wght 700) | 16 | ASCII 0x20–0x7E, `·`, `°` | battery name titles, `CELLS`, menu names |
| kTag | Orbitron Bold | 11 | ASCII, `·`, `°` | `VOLT AMPS WATT TEMP`, bar `PREV MODE NEXT` |
| kValue | Rajdhani Bold | 24 | ASCII, `·`, `°` | single-view values |
| kSmall | Rajdhani Bold | 17 | ASCII, `·`, `°` | header, pills, value lines, info line |
| kSoc | Rajdhani Bold | 44 | `0123456789%-` (no `.`) | overview SOC |
| kSocBig | Rajdhani Bold | 80 | `0123456789%-` (no `.`) | single-view SOC |

The glyph sets are as built (`tools/fonts/README.md`): 97 glyphs in each ASCII font, 12 in each SOC font.

The sizes are starting points; plan task 2 fixes them from a device screenshot. Budget: about 100 KB of
flash in total.

### Glow

A glowing element is drawn twice: first a halo in `blend565(colour, kBg, 160)` offset by ±2 px horizontally
and vertically and ±1 px diagonally (text) or as a 2 px wider outline (shapes), then the element in its
full colour. Glow is used on the SOC numbers, battery outlines and lit segments, and the titles.

## Screens (320 × 240)

Header 18 px (y 0..17), content y 20..221, button bar y 222..239 with a 1 px magenta line at y 221.

### Header

Same content and rules as HUD (README "Header"), drawn in kSmall: clock (amber `--:--` until valid), WiFi
icon (green/amber/red/grey, `SETUP` while the hotspot is open), device battery with a bolt on USB, `M` for
MQTT, red `NO SD`; right side: busy text in magenta, the menu name on menus, `NET +x.x W` in white on the
overview, the glyph and state label in the battery colour on a battery view.

### Single battery (also each PREV/NEXT battery view; the overview when one battery is paired)

```
06:36 ≋ ▮100%                              ▲ CHG
 ▄▄▄▄     ECO1A2B                    ← kTitle magenta, glow
┃████┃    20Ah · BT -67dBm           ← kSmall: capacity kLabel, BT in its signal colour
┃░░░░┃    87%                        ← kSocBig white with glow, % in the battery colour
┃████┃   ( ▲ CHARGING · FULL IN 3H 05M )   ← pill: outline and text in the battery colour
┃████┃    VOLT          AMPS          ← kTag kLabel
┃████┃    13.28 V       +4.20 A       ← kValue white, unit kLabel
┃████┃    WATT          TEMP
┃████┃    55.8 W        26 °C         ← synthwave floor (kMagentaDim) behind the value rows
  ◂ PREV              MODE              NEXT ▸
```

- Vertical battery about x 10..78, y 24..216 with a nub on top; 10 segments lit from the bottom
  (`view::litSegments(soc, 10)`) in the battery colour with glow; unlit segments kTrack; the outline glows
  in the battery colour.
- While charging, the first unlit segment is the pulse segment: static it is drawn `blend565(kTrack,
  colour, 96)`; with the pulse running, `blend565(kTrack, colour, pulseLevel)`.
- Pill glyphs: ▲ charging, ▼ discharging, ■ idle / no link / waiting, ! alerts (drawn as primitives).
- Stale: values grey, pill `NO LINK · 12 MIN AGO` grey, battery outline grey.
- Temperature: `view::shownTempC` (red while the TEMP alert is active), in the chosen unit.
- Tap the battery icon or the SOC: open the cells page (`Action::ToggleCells`).

### Overview, 2 batteries

Two rows (y 20..120 and 121..221), each:

```
ECO1A2B ( ▲ CHARGING )                     87%      ← name kTitle white; pill; SOC kSoc in the battery colour, glow
╔══════════════════════════════════════════╗▌       ← horizontal battery, 10 segments, nub right
13.28V   +4.20A   55.8W   26°C   FULL IN 3H 05M     ← kSmall white; estimate kLabel
```

- Pill here holds `view::stateWord` only.
- The value line shrinks letter spacing, then drops the estimate, if it does not fit.
- Tap a row: open that battery (`Action::OpenDetail`, index).

### Overview, 3–4 batteries

Four rows of about 50 px (a missing 4th battery is `EMPTY SLOT`):

```
[ECO1A2B]  ▐██████████▌   87%    +55.8W
                                 CHG · 26°C
```

- Name in a box outlined in the battery colour (kSmall, cut with `..` if too long).
- Mini horizontal battery, 10 segments, in the battery colour.
- SOC in kSoc-size digits (or kValue if it does not fit), white with the % in the battery colour.
- Right column: power (signed, `+55.8W` / `-87.8W`) in white, below it `CHG · 26°C` in kLabel.
- Stale: the row after the name box is a dashed outline with `NO LINK · 12 MIN AGO` (or `NO READING`).
- Empty slot: a dashed outline with `EMPTY SLOT`, no tap.
- Tap a row: open that battery.

### No batteries

A dashed outline with `NO BATTERIES` and `MODE > NEXT > PAIR` in kSmall, like HUD.

### Cells page

HUD's cells page in Neon dress: title `ECO1A2B // CELLS` in kTitle magenta; one row per cell with its
voltage and a segment bar (kGreen in range, kRed outside the cell limits); right column the six
temperatures, then capacity (as HUD; the bottom line has no room for it beside REMOVE); bottom
min / max / spread, cycles, SOH. REMOVE → CONFIRM exactly as HUD
(hidden in demo mode). Tap the left area to go back.

### Menus, button bar, setup banner

- Palette: bg kBg, panel/button kPanel, button edge kMagenta, text kText, muted kLabel, accent kMagenta,
  ok kGreen, warn kAmber, alert kRed, stale kGrey; label fonts are the HUD bitmap fonts (menus stay
  legible and unchanged in layout); `squareButtons = true`.
- Bar: `◂ PREV` and `NEXT ▸` in kText, `MODE` in kMagenta, kTag font; in menus `◂ BACK · CLOSE · NEXT ▸`.
- Setup banner: magenta outlined box above the bar with `JOIN WIFI BMS-Monitor-Setup` and the password.

## Pulse

- Runs only when `view::shouldAnimate` is true: theme Neon, USB power, screen at full brightness (not
  dimmed), a battery view on screen (Screen::View, not the cells page), and a battery visible on that view
  is charging with a fresh reading.
- `Model.pulse` (int, −1 = off, else 0..255) is set by the app from `view::pulseLevel(millis())`.
- While it runs the app renders every 125 ms; otherwise once a second as today. `PowerManager` gains
  `bool screenFull() const` (screen On, not Dim).

## Console and tools

- `demo theme <hud|neon|classic>`: use that theme until the next restart; not saved. `ui theme` gains
  `neon` and still saves.
- `tools/demo_sheet.py --theme <name>`: sends `demo theme <name>` before each shot's commands; the
  sheet title names the theme. The final restart returns the device to its saved theme.
- `tools/make_vlw.py SRC.ttf OUT.h NAME --px N [--chars "..."] [--wght 700]`.

## Testing

- Native: `blend565`, `pulseLevel`, `shouldAnimate`, `stateWord`, `pillText`, `nextTheme`, theme parse/round trip,
  existing tests updated (`theme = neon` now parses as Neon; an unknown value such as `glass` still gives
  HUD).
- Device: HUD and Classic screenshots unchanged by the refactor (except the BT colour); Neon checked with
  `tools/demo_sheet.py --theme neon` against the mockup; the user's look-and-feel check.

## Build order

1. Theme interface with HUD and Classic behind it; BT good signal blue in HUD.
2. Font converter, the six embedded fonts, a font test screenshot on the device.
3. `neon` setting and `nextTheme`; Neon palette, header, button bar, menus, setup banner; `demo theme`;
   `demo_sheet.py --theme`.
4. Neon single view and cells page.
5. Neon 2-battery and 3–4 battery overviews, no-battery view. **Stop: demo sheet to the user.**
6. The pulse.
7. README, final Neon demo sheet, the user's device check.
