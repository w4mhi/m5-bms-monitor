# Startup screen and header battery colour — design

Date: 2026-12-18 · Status: approved · Tracker: BMS-57 (startup screen), BMS-51 (header battery colour)

## Startup screen (BMS-57)

The user's brand logo (`Logo_COL.bmp`, 1080×1080, robot and gear on black) shows while the device starts.

- **Built into the firmware** (user choice A). `tools/make_splash.py` converts the source image once: it trims the
  black margins (pixels with luminance ≤ 24 count as background), fits the result into 260×192 with LANCZOS
  (aspect kept; the user's logo becomes 186×192), and writes a compressed PNG as a `const uint8_t` array to
  `src/ui/splash/splash_logo.h`, with its width and height. A downscaled copy of the source (longest side 512 px)
  is committed as `tools/splash/logo.png` so the header can be regenerated; the README gives the command.
- **When** (user choice A): only on a cold boot (power-on, reset, after flashing: `WakeReason::ColdBoot`). Timer
  and touch wakes skip it, so a tap on battery power still goes straight to the readings.
- **How long:** from the start of `App::setup` until start-up is done, and at least 2 s (`kSplashMinMs = 2000`).
  If WiFi can't join and the portal starts, the first poll's busy screen replaces the splash early, as today.
- **Layout (320×240, black):**
  - Logo centred horizontally, top at y 22 (for the 186×192 logo: x 67, y 22).
  - Callsign `W4MHI` in the top-right corner: Orbitron Bold 16 (`neon::titleFont()`), right edge x 314, top y 3,
    in the logo's blue #058CC9 (RGB565 0x0479). A single constant `kCallsign` in `src/ui/Splash.cpp`.
  - Status line centred at the bottom, top y 220: Rajdhani Bold 17 (`neon::smallFont()`), grey #8C8C96
    (RGB565 0x8C72): `<step> · v<FW_VERSION>`, e.g. `Joining WiFi · v0.1.0`.
- **Steps shown:** `Starting` (first frame), `Reading settings` (SD card and config), `Starting Bluetooth`,
  `Joining WiFi` (only when WiFi is on), then the battery screen.
- **Screen on early:** `PowerManager::begin()` leaves the backlight at 0; on a cold boot the setup lights it with
  the default display settings for the first frame, then with the saved brightness once settings are loaded.
- **Checking it:** console `splash [text]` draws the startup screen with that status text and holds it for 15 s
  (the loop doesn't render while held, and `shot` dumps the held frame without re-rendering), so
  `tools/demo_sheet.py` can capture it as an extra shot `splash` without a restart.

## Header battery colour (BMS-51)

The device (Core2) battery icon in the header takes the green/amber/red scale; the percentage stays.

- Rule (`view::deviceBatteryLevel(int pct)`, tested): unknown (pct < 0) → None (label colour, as today);
  ≥ 50 % → Good (green); 20–49 % → Fair (amber); below 20 % → Poor (red). 50 reuses `kSocGoodPct`; 20 is
  `kDeviceBatteryLowPct`.
- HUD and Neon (shared `chrome::deviceBattery`): outline, fill and percentage in the level colour; the USB bolt
  stays in the accent colour.
- Classic (status bar text `USB 100%  next 4:21`): the `USB/BAT nn%` part in the level colour (palette ok / warn /
  alert), the `next m:ss` part unchanged.

## Testing

Native tests for `deviceBatteryLevel` and the splash hold helper; `tools/test_make_splash.py` for the converter
(margins trimmed, fits 260×192, aspect kept, valid PNG). On the device: one capture session (HUD header with the
coloured battery, and the `splash` shot), then the user power-cycles the Core2 to see the real startup screen.
