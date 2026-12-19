# Charge / discharge mark on every battery screen — design

Date: 2026-12-18 · Status: approved (the mockups are not kept; the real screens are in `docs/screens/`) · Tracker: BMS-60

The user wants to see at a glance which battery is discharging. HUD's `▲ CHG` / `▼ DIS` label is too small. Every
battery screen of every theme gets a large direction mark next to the charge %; a discharging battery's mark blinks.

## Rule (all themes)

| Battery | Mark |
|---|---|
| Charging: current ≥ +0.10 A (`view::kFlowThresholdA`) | ▲, steady |
| Discharging: current ≤ −0.10 A | ▼, blinking 1 s on, 1 s off |
| Idle, stale (NO LINK), no reading yet | none |

- Colour: the battery's own colour in that theme (green / amber / red by charge level, red on any alert), so a low
  battery shows a red blinking ▼. No new colours.
- The small labels (`▲ CHG`, Neon's pill, the header state) stay as they are (except the Neon 2-battery pill's short
  word, below) and do not blink. Neon's charging pulse
  stays.
- `view::Mark directionMark(bool hasReading, bool stale, float current_a)` → `None / Up / Down` (tested), built on
  the existing `view::flow`.
- Blink phase: `view::blinkOn(ms)` = the mark is shown in even seconds (`(ms / 1000) % 2 == 0`) (tested). Up marks
  ignore it.
- Redraw: when the screen isn't animating, the app already redraws once a second; it now redraws on each change
  of the second (`view::secondChanged(lastMs, nowMs)`, tested) instead of 1000 ms after the last frame, so every
  blink phase is drawn once. No extra frames; works on the Core2's own battery while the screen is on.
- Screenshots: the console `shot` renders with the blink phase forced on, so captures always show ▼ marks.

## Placement

Sizes are width × height of the filled triangle; positions are from the approved mockups. Keep at least 4 px to
any text; where a % would touch the mark, the % takes its next smaller size (the existing fit logic).

**HUD** (flat triangles):
- 2 batteries: 18 × 12, centred under the % in the gap at the bottom of each gauge (centre x of the gauge, top
  `cy + 23`).
- Single battery (also the 1-battery view): 18 × 12, centred under "SOC" (centre x 80, top 134).
- 3–4 battery grid: 14 × 11, 6 px right of the %, vertically centred on its digits; the % fit reserves 6 + 14 + 4
  px before V and A (4 px: with 6 most values would drop to the smallest % size). When even the smallest % leaves
  less room (e.g. 100% at 10 A or more), the mark is centred between the % and V/A: closer than 4 px, never
  overlapping.
- Cells page: 14 × 11, 8 px after the title, vertically centred on its caps.

**Neon** (triangle with a halo: the same triangle 3 px wider on each side and 2 px taller above and below in a dim
shade of its colour, as Neon's other glows):
- Single battery: 24 × 20, 10 px right of the big %, vertically centred on its digits.
- 2 batteries: 20 × 16, 10 px left of the big %, vertically centred on its digits. When the name would be cut
  beside the long pill (`▼ DISCHARGING`), the pill shows its short word (`▼ DIS` / `▲ CHG`); only if the name
  still doesn't fit is it cut (user's choice: real names such as ECO1A2B stay whole).
- 3–4 battery grid: 14 × 11, centred between the mini battery and the %; the mini battery is 16 px narrower (12 left
  only 2 px before "100").
- Cells page: 14 × 11, 8 px after the title, vertically centred on its caps.

**Classic**:
- Battery cards: the flow arrow moves from after the value line to beside the % (left of it, 6 px gap, sized to
  the % font: 14 × 12 with the big font, 10 × 8 with the small ones), and follows the rule above (▼ blinks).
- Detail screen: the mark 8 px after the battery name, sized to the name font.

## Tools and checks

- `tools/demo_sheet.py --theme` accepts a comma-separated list (`hud,neon,classic`): one serial session switches
  themes with `demo theme`, and with several themes `--screens DIR` writes `DIR/<theme>/<shot>.png` (no sheet; the
  sheets are laid out afterwards with `--from`, without the device).
- Native tests for the three rules. On the device: one flash and one capture session for all three themes; the
  reference screens in `docs/screens/{hud,neon,classic}/` and the sheets `docs/designs/{hud,neon}-demo-screens.png`
  are regenerated; the user checks the blink on the device.
