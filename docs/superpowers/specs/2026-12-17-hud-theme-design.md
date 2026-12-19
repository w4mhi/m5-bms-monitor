# HUD theme: design

Date: 2026-12-17 · Status: approved · Tracker: BMS-22

The user's mockups are in `docs/designs/themes-hud-neon-glass.png`. It is a 3×3 grid: the rows are HUD, Neon and Glass, and the columns are 1, 2 and 3–4 batteries. This spec covers **HUD**, which is row 1, plus the theme framework that Neon and Glass will plug into later.

## Goal

Restyle the main screens to the HUD mockup. The theme is chosen on the device and in `config.ini`. Today's look stays available as **Classic**.

## Scope

In:
- the theme setting (`hud`, `classic`) and the temperature unit setting (°C/°F);
- new navigation, with the button bar showing ◂ PREV · MODE · NEXT ▸;
- the HUD header and button bar;
- the HUD overviews for 1, 2 and 3–4 batteries;
- the HUD single-battery view and cells page;
- the HUD palette for the menu screens;
- per-battery Bluetooth signal and WiFi signal;
- a debug `demo` command for screenshots.

Out:
- the Neon and Glass themes;
- the Glass "charge power, last 30 min" chart;
- any change to CSV or MQTT, which stay in °C with the same columns and keys;
- bank totals other than net watts.

## Navigation

The views form a loop. PREV and NEXT move through it, wrapping at both ends:

```
Overview → battery 1 → battery 2 → … → battery N → Overview
```

- **Overview:** the layout depends on the number of paired batteries.
  - 1 battery: the single-battery view.
  - 2 batteries: two panels side by side.
  - 3–4 batteries: a 2×2 grid.
  - 0 batteries: a prompt to pair, pointing at MODE.
- **Panels:** tapping a panel on the overview opens that battery's single view.
- **Cells page:** tapping the gauge on a single view toggles its cells page. PREV and NEXT leave the cells page and move to the neighbouring view.
- **Buttons on the views:**
  - A is PREV and C is NEXT.
  - B (MODE) opens the menu on a **short press**. The press acts on release, so a hold never also opens the menu.
  - **Holding B for 1 s** refreshes now, once per hold.
- **Buttons on the menu screens** (Settings pages, Pair, Alerts): A is Back, B closes the menu and returns to the view you left, and C goes to the next Settings page.
- **After a wake or a cold boot,** the device starts on the overview.

## Header (18 px, every view and menu)

- **Left:**
  - the clock `HH:MM`, in amber while the clock has never been set;
  - the **WiFi icon**, coloured by signal: green at −60 dBm or better, amber from −61 to −72, red below −72, grey when disconnected. While the hotspot is open, the icon is replaced by the text `SETUP`;
  - **MQTT** as a small `M`: green when connected, red when it is enabled but not connected, hidden when disabled;
  - the **device battery** icon, filled to its level, with the % and a bolt on USB;
  - `NO SD` in red when the card is missing.
- **Right:**
  - on the overview, `NET ±xx.x W`: the sum of `power_w` over fresh readings, or `NET --` when there are none;
  - on a single view or cells page, the battery's state label.
  - While a poll runs, the right side shows `READING ECO1A2B…` instead.
- The next-reading countdown and the IP address move to Settings page 1.

## Battery state

| State | Rule (first match) | Colour | Label |
|---|---|---|---|
| Waiting | no reading yet and the last poll didn't fail | grey | `WAITING` |
| No reply | the NO REPLY alert is active (missed polls ≥ limit) | red | `! NO REPLY` |
| Stale | the last poll failed (the alerts of an old reading are not shown) | grey | `NO LINK` |
| Alert | any other alert active | red | `! LOW`, `! CELL`, `! TEMP` |
| Charging | current ≥ +0.10 A | cyan | `▲ CHG` |
| Discharging | current ≤ −0.10 A | amber | `▼ DIS` |
| Idle | otherwise | dim cyan | `■ IDLE` |

- **Alert label priority:** NO REPLY, then LOW (SOC), then CELL (cell low, high or spread), then TEMP.
- **Waiting:** a battery with no reading yet shows `WAITING` in grey.
- **Estimates:**
  - Charging: `FULL IN 3h 05m`, from (full Ah − remaining Ah) ÷ current.
  - Discharging: `LEFT 6h 10m`, from remaining Ah ÷ |current|.
  - Idle: `IDLE`.
  - Over 99 h shows `>99h`; full Ah = 0 shows `--`.
- **Temperature shown:** the hottest of t1–t4 in the chosen unit. °F = °C × 9/5 + 32, rounded to a whole degree.
- **Bluetooth signal text** `BT -67dBm`: green at −75 or better, amber from −76 to −88, red below −88. `BT --` means unknown.

## Layouts (320×240)

- **Regions:** header y 0–17, content y 19–221, button bar y 222–239. Bar labels sit over the three touch buttons at x ≈ 53, 160 and 267.
- **Panel frame:** every panel has corner brackets in its state colour.
- **2 batteries:** two panels, each 156 wide, filling the content area. Each panel has:
  - a title row with the name and the state label;
  - a small line `20Ah · BT -67dBm`;
  - a 270° arc gauge with tick marks and the SOC % in the centre;
  - two value rows, `13.28 V  +4.20 A` and `55.8 W  25 °C`;
  - a bottom line with the estimate.
- **Single battery:**
  - left, a large 270° gauge with the SOC % and `SOC`, and below it the name and `20Ah · BT -67dBm`;
  - right, label/value rows for VOLTAGE, CURRENT, POWER and TEMP behind a vertical accent rule;
  - bottom, `TIME TO FULL 03:05` (or `TIME LEFT` or `IDLE`) and a 20-segment SOC bar.
- **Cells page:**
  - one row per cell, with the voltage and a segmented bar spanning `cell_low_v`–`cell_high_v`;
  - T1–T4, MOS and AMB temperatures;
  - `MIN`, `MAX` and `Δ mV`;
  - `CYCLES`, `SOH` and `remaining / full Ah`.
  - The title row reads `ECO1A2B · CELLS`.
  - A small `REMOVE` button (tap once, then `CONFIRM`) removes the battery. This replaces the Remove button on today's Detail screen.
- **3–4 batteries:** a 2×2 grid of panels about 156×100. Each panel has:
  - the name and state label;
  - a big SOC %, with V and A beside it;
  - a 12-segment bar;
  - `55.8W · 25° · 3h05m`.
  - An unused slot shows a dashed frame with `EMPTY SLOT`. Capacity and Bluetooth signal appear only on the single view.
- **Menus:** they keep today's layouts in HUD colours and fonts.
  - **Settings page 1:** Interval, Brightness, Theme, Temperature, and the line `Next reading m:ss · IP a.b.c.d`.
  - **Settings page 2:** MQTT, Alert sound, Pair, Alerts and Network.
  - The Alerts screen shows the temperature limit in the chosen unit; it is still stored in °C.

## Look

- **Palette** (RGB, converted to RGB565):

  | Role | Colour |
  |---|---|
  | background | `#04080C` |
  | cyan | `#22D3EE` |
  | dim cyan (ticks, empty segments) | `#0E3B47` |
  | text | `#E6F6FA` |
  | labels | `#7FA3AE` |
  | amber | `#FFB020` |
  | red | `#FF4D4F` |
  | grey | `#5B6B73` |

- **Fonts:**
  - Numbers use Orbitron: the built-in `Orbitron_Light_24` and `_32`. If the screenshots look too thin next to the mockup, embed Orbitron Bold (SIL OFL) as a GFX font. The user approved Orbitron.
  - Labels and the header use a small fixed-width font, spaced in capitals as in the mockup. Pick whichever built-in font matches the screenshots best.
- **Drawing:** everything is drawn into the existing full-screen sprite, so the screen doesn't flicker.

## Settings

- `[display] theme`: `hud` (default) or `classic`. An unknown value falls back to `hud`.
- `[display] temp_unit`: `C` (default) or `F`.
- Both are stepped on Settings page 1 and saved like every other setting (debounced, written to the card and NVS).

## Data

- **Bluetooth signal:** BmsClient records `NimBLEClient::getRssi()` once connected.
  - It is kept per battery in the view state and the RTC-retained state, so it survives deep sleep. The retained layout check (`kMagic ^ sizeof`) covers the size change.
  - It is not added to CSV or MQTT.
- **WiFi signal:** `WiFi.RSSI()` is read while connected.

## Code structure

- **`src/core/ViewMath.{h,cpp}`:** pure functions, unit-tested on the Mac.
  - charge state and its label;
  - alert label priority;
  - the estimate and its text;
  - net watts;
  - hottest temperature;
  - the temperature text in °C/°F;
  - signal bands for WiFi and BLE;
  - lit segments;
  - next and previous view in the loop.
- **`src/ui/`:**
  - A theme interface, chosen by `settings.display.theme`, with:
    - a palette (colours and fonts) used by the shared menu screens;
    - draw functions for the header, button bar, overview, single view and cells page.
  - `ThemeHud` implements it. `ThemeClassic` wraps today's Home and Detail drawing.
  - Neon and Glass will later add one theme file each.
- **`Model`:** gains the current view (0 = overview, i + 1 = battery i), the cells-page flag, the Settings page, the Bluetooth signal per battery and the WiFi signal.
- **App:** maps the buttons as described under Navigation. Hold detection uses M5Unified's button hold state for B.

## Debug `demo` command

- `demo <1|2|3|4>` loads fake batteries covering each state: charging, discharging, idle, low SOC and no link.
- While a demo is loaded, nothing polls, logs or publishes.
- `demo off` restores the real batteries and polls at once.
- It exists so every layout can be screenshotted over serial.

## Testing

- **Native:** ViewMath tests covering each state rule, estimate boundaries (0 A, full Ah 0, >99 h), °F rounding, the signal-band edges and view wrap-around in both directions. All existing tests keep passing.
- **Device:** screenshots over serial of:
  - the 2-battery overview with real data;
  - the single view and cells page;
  - the demo 1-, 3- and 4-battery layouts, with each state colour;
  - °F;
  - both Settings pages;
  - Classic.

  Each screenshot is compared with the mockup before the user checks it.
- **User check on the device:** PREV, NEXT and MODE (short press and hold), the tap targets, readability at arm's length, and the theme and unit switches.
