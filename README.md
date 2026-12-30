# M5 BMS Monitor

Firmware for the M5Stack Core2 and Tab5 that reads Eco-Worthy LiFePO4 batteries over Bluetooth,
shows them on the touchscreen, logs every reading to the SD card, and publishes to
Home Assistant over MQTT. Both run on USB or on their own battery (see [Power](#power)).

| Tab5, Nixie | Core2, Meter |
| --- | --- |
| ![Tab5 with two batteries in the Nixie theme](docs/screens/tab5/nixie-2-batteries.png) | ![Core2 with two batteries in the Meter theme](docs/screens/meter/demo2.png) |

There are five [themes](#themes) on both: HUD, Neon, Meter, Nixie and Matrix.

Design: `docs/superpowers/specs/2026-12-17-m5-bms-monitor-design.md`

## Build and flash

```bash
pio test -e native                                                   # unit tests on the Mac
pio run -e core2 -t upload --upload-port /dev/cu.usbserial-XXXX
```

Upload runs at 230400 baud; faster speeds corrupt transfers through this Mac's driver.

## Tab5

```bash
pio run -c tab5.ini -t upload --upload-port /dev/cu.usbmodemXXXX
```

The same app as the Core2, with its own screens. `tab5.ini` is a separate file because its platform (pioarduino) has packages
with the same names as the Core2's: it keeps its own tools in `~/.platformio-tab5`. The code that differs is in
`src/hw/core2/` and `src/hw/tab5/`; the dials, tubes and LED dots in `src/ui/retro/` are shared by both.

- **Screen:** its own 1280x720 screens in the HUD, Neon, Meter, Nixie and Matrix themes (`src/ui/wide/`).
  They are worked by touch: the tab bar at the bottom replaces the Core2's buttons. Once a second only the header, the blinking marks and the charging cells are redrawn.
- **Power:** on its NP-F550 battery it follows the same rules as the Core2 (see [Power](#power)). The header shows
  `USB` or `BATTERY` with the level. Two things work differently inside (`src/hw/tab5/Board.cpp`):
  - The board cannot measure the USB voltage, so the battery's current tells: a drain of 50 mA or more in 3 readings
    in a row (about 3 s) means battery; charging, resting, or a computer on the USB port means USB.
  - Touch does not work while it sleeps: the panel scans for touches only while it gets a picture. The accelerometer
    wakes it instead. It keeps recording, and twice a second the ESP32-P4 wakes for about 7 ms to look for a tap
    (a jolt of 75 mg or more; raise `[on_battery] tap_mg`, "Tap to wake" on the POWER page, if knocks wake it). Any knock or picking it up wakes it too. The ESP32-C6 and the
    display are off meanwhile, and waking is a restart. `power` on the console counts the sleeps and wakes and shows
    the largest jolt and the current of the last sleep.
- **Dimming:** the backlight alone hardly gets darker, so a dimmed screen also shows darker colours
  (`WideUi::setDimmed`, `setBacklight` in `src/hw/tab5/Board.cpp`).
- **Bluetooth and WiFi** run on the Tab5's ESP32-C6. Its firmware should be ESP-Hosted 2.13.1: `experiments/tab5-ble`
  shows the version (`info`) and can update it (`c6update`; the steps are in its `src/main.cpp`).
- **Connects to a weak battery** sometimes fail and are retried, for up to about 15 s per try of a poll. The console
  prints `ble: ... connect attempt N failed`.
- **SD card:** works as on the Core2, also when inserted while running (it is picked up at the next reading).

### Tab5 themes

Settings → Theme steps through them: HUD → Neon → Meter → Nixie → Matrix. The pictures show demo batteries.

| | Two batteries | One battery | Three or four |
| --- | --- | --- | --- |
| HUD | ![HUD, 2 batteries](docs/screens/tab5/hud-2-batteries.png) | ![HUD, 1 battery](docs/screens/tab5/hud-1-battery.png) | ![HUD, 4 batteries](docs/screens/tab5/hud-4-batteries.png) |
| Neon | ![Neon, 2 batteries](docs/screens/tab5/neon-2-batteries.png) | ![Neon, 1 battery](docs/screens/tab5/neon-1-battery.png) | ![Neon, 4 batteries](docs/screens/tab5/neon-4-batteries.png) |
| Meter | ![Meter, 2 batteries](docs/screens/tab5/meter-2-batteries.png) | ![Meter, 1 battery](docs/screens/tab5/meter-1-battery.png) | ![Meter, 4 batteries](docs/screens/tab5/meter-4-batteries.png) |
| Nixie | ![Nixie, 2 batteries](docs/screens/tab5/nixie-2-batteries.png) | ![Nixie, 1 battery](docs/screens/tab5/nixie-1-battery.png) | ![Nixie, 4 batteries](docs/screens/tab5/nixie-4-batteries.png) |
| Matrix | ![Matrix, 2 batteries](docs/screens/tab5/matrix-2-batteries.png) | ![Matrix, 1 battery](docs/screens/tab5/matrix-1-battery.png) | ![Matrix, 4 batteries](docs/screens/tab5/matrix-4-batteries.png) |

To take them again: `demo theme <name>`, `demo 2` or `demo 4` and `ui view <n>` on the console, then `tools/screenshot.py`.

## First use

1. Put a FAT32 microSD card in the Core2. The device creates `bms-monitor/config.ini`.
2. On a cold boot with WiFi allowed (see [Power](#power)), the device opens the hotspot
   `BMS-Monitor-Setup` when no WiFi network is saved or none connects. Scan the QR code on
   the screen with the phone camera to join it (or join it by hand with the 8-digit password
   shown), then open `192.168.4.1`; the form takes a WiFi network and the MQTT broker. Once the
   Core2 is on your WiFi, Settings page 2 → Network opens the same form on your WiFi instead
   (see [Setup page](#setup-page)).
3. Button B (MODE) → NEXT to settings page 2/2 → Pair → Scan, then tap each battery. A battery
   keeps its BLE name (`ECO1A2B`), which matches the label on the battery.

Up to 4 batteries and 8 WiFi networks.

## Setup page

Settings page 2 → **Network** opens the settings form (add or update a WiFi network, the MQTT
broker). The screen shows a QR code, the address, an 8-digit code or password and `CLOSES IN m:ss`.

- **On your WiFi** (the Core2 is connected): the form is served at the Core2's own address. Scan
  the QR code with the phone camera and the page opens unlocked; on a computer, open the address
  and type the code. The code is new each time the page opens. After 5 wrong codes the page closes.
  A correct code gives the browser a session cookie that stops working when the page closes.
- **Not on WiFi:** the setup hotspot `BMS-Monitor-Setup` opens instead (also at a cold boot with no
  WiFi). Its QR code joins the hotspot; then open `192.168.4.1`.
- **Saving:** MQTT changes take effect when the page closes, 3 s after the save. A changed or new
  WiFi network is used the next time the Core2 joins that network; the page on your WiFi never
  reconnects WiFi.
- **Closing:** 3 s after a save, after 10 minutes, with **CLOSE** (middle button), or when WiFi drops.
  While the page is open the Core2 stays awake; the page on your WiFi pauses battery readings until
  it closes (the hotspot pauses them only while a phone is joined).
- **Plain HTTP:** your WiFi's encryption covers the air, but another device on your network could
  in principle read what is typed into the page. That is why it opens only on request and for at
  most 10 minutes. Saved passwords are never sent back to the browser.
- The code, the cookie and the hotspot password exist only while the page is open. They are shown
  on the screen only: never on the serial console, in a log or on the card, and `shot` refuses
  while a setup page is open.

## Startup screen

![Startup screen](docs/screens/startup.png)

On power-on, after a reset and after flashing, the device shows its startup screen: the
logo, the callsign `W4MHI` in the top right corner and, at the bottom, the current step with the
firmware version (`Joining WiFi · v0.1.0`). It stays up until start-up is done, and at least 2 s.
The steps are `Starting`, `Reading settings` (SD card and `config.ini`), `Starting Bluetooth` and
`Joining WiFi` (only when WiFi is allowed, see [Power](#power)), then `Ready`; then the battery screen follows.
If no WiFi network joins and the setup hotspot opens, the first reading's screen replaces it early.
Wakes from sleep (the timer or a tap) skip it: a tap on battery goes straight to the readings, and
a timer wake on battery keeps the screen dark.

The screen lights at the default brightness (60 %) for the first step and switches to the saved
`brightness` once the settings are read.

To change the logo, replace `tools/splash/logo.png` (a logo on a black background; the black
margins are trimmed and the rest is fitted into 260×192), regenerate the header, then rebuild and
flash:

```bash
python3 tools/make_splash.py tools/splash/logo.png src/ui/splash/splash_logo.h   # needs Pillow
```

The callsign is `kCallsign` in `src/ui/Splash.cpp`. The `splash [text]` console command shows the
startup screen for 15 s without a restart, for screenshots:
`tools/demo_sheet.py /dev/cu.usbserial-XXXX --only splash --screens DIR` writes `DIR/splash.png` (without
`--screens` the shot goes to a temporary directory and is deleted).

## Buttons and screens

The three buttons are labelled on the bar at the bottom of the screen.

| Button | On the battery views | On the menus |
| --- | --- | --- |
| A | PREV: previous view | BACK: one step up (Alerts and Pair to Settings, settings page 2 to page 1, page 1 to the views) |
| B (MODE) | short press: open the menu (Settings). Hold 1 s: refresh now | CLOSE: back to the views |
| C | NEXT: next view | NEXT: the other settings page (Settings only) |

- **Touch feedback:** a press that does something gives a short buzz; holding MODE buzzes again when the refresh
  starts. The Tab5 has no vibration motor: it clicks softly and lights up what is touched. Settings → Touch
  feedback turns the buzz or click off.
- **Views:** with 2 or more batteries, the first view is the overview of all of them, followed by
  one view per battery; PREV and NEXT wrap around. With 1 battery there is only its own view.
  The overview shows 2 batteries as two panels, 3 or 4 as a grid (rows in Neon and Matrix); tap a panel to open that battery.
- **Cells page:** tap the gauge on a battery view to see its cells (min, max, spread, cycles, SOH).
  Tap the cell list again to return to the gauge. PREV and NEXT leave the cells page for the
  previous or next view (with one battery they go back to its gauge).
- **Remove a battery:** on its cells page, tap REMOVE, then CONFIRM. Leaving the cells page
  cancels CONFIRM (PREV, NEXT, a tap on the cell list, or MODE).
- **No batteries paired:** the screen says `NO BATTERIES PAIRED` and `TAP TO PAIR`; tap the
  screen to open Pair.
- **Settings:** page 1 has USB read (the interval), Brightness, Theme and Temperature; page 2 has MQTT, Alert
  sound, Touch feedback, Pair, Alerts and Network; page 3 has the [power](#power) times. Theme steps through all five (see [Themes](#themes)).
  Temperature switches the screens between °C and °F. The log file, the MQTT messages and the limits in `config.ini` stay in °C.

## Themes

On the Core2 (the Tab5 has [its own set](#tab5-themes)): five looks, one set of buttons and views. Pick one in Settings page 1 → Theme (each tap goes
to the next: HUD → Neon → Meter → Nixie → Matrix), or set `theme = hud | neon | meter | nixie | matrix` under `[display]` in
`config.ini`. The default is `hud`. `temp_unit = C | F` is in the same section.

- **HUD:** the default; the header and battery states below describe it.
- **Neon:** the same information in a synthwave look with smooth fonts.
- **Meter:** old needle instruments with an amber bulb behind the dial, counter drums, and a row of small bulbs per cell. The
  red zone of the dial ends at the "charge below" limit.
- **Nixie:** glowing digits in glass tubes. The small tube shows + charging, - discharging, and is dark when idle.
- **Matrix:** 5x7 LED dots, green charging or idle, amber discharging, red with an alert.

| HUD | Neon |
| --- | --- |
| ![HUD, 2 batteries](docs/screens/hud/demo2.png) | ![Neon, 2 batteries](docs/screens/neon/demo2.png) |

| Meter | Nixie | Matrix |
| --- | --- | --- |
| ![Meter, 2 batteries](docs/screens/meter/demo2.png) | ![Nixie, 2 batteries](docs/screens/nixie/demo2.png) | ![Matrix, 2 batteries](docs/screens/matrix/demo2.png) |
| ![Meter, 1 battery](docs/screens/meter/demo1.png) | ![Nixie, 1 battery](docs/screens/nixie/demo1.png) | ![Matrix, 1 battery](docs/screens/matrix/demo1.png) |
| ![Meter, 4 batteries](docs/screens/meter/demo4.png) | ![Nixie, 4 batteries](docs/screens/nixie/demo4.png) | ![Matrix, 4 batteries](docs/screens/matrix/demo4.png) |

All demo screens side by side: [HUD](docs/designs/hud-demo-screens.png),
[Neon](docs/designs/neon-demo-screens.png).

Neon screens:

- **1 battery:** a vertical 10-segment battery, the SOC in large glowing digits, a state pill
  (the state word with the time to full or left, or how long ago the last reading was, for example
  `CHARGING · FULL IN 3H 06M`), a synthwave floor, and VOLT, AMPS, WATT and
  TEMP.
- **2 batteries:** the overview has one large row per battery.
- **3 or 4 batteries:** the overview has four compact rows. An unused slot shows
  `EMPTY SLOT`; a battery whose link is down shows a dashed `NO LINK` outline with its age.
- **Cells page:** tap the battery or the SOC on a single view, as in the other themes.

Colours: a battery is green at SOC 50 % or more, amber below, red on any alert, grey with no link.
The Bluetooth signal (`BT -67dBm`) is blue when good, amber when fair, red when poor in HUD and
Neon.

Neon pulses the charging segment of the battery. It does this only on USB power, with the screen at
full brightness, and with a charging battery on a battery view. While it pulses, the whole screen is
still drawn once a second; the frames in between (every 125 ms) redraw and send only the pulsing
segment (while the setup screen is up, real or `demo banner`, nothing pulses). At any other time the screen redraws once a second as before, so the battery life is
unaffected, and the segment stays at its resting level (partly lit). Screenshots (`shot`) always
draw it at the resting level, so the same screen gives the same picture; `demo pulse <0-255|off>`
holds it at another level.

For screenshots, `demo theme <hud|neon|meter|nixie|matrix|off>` draws in a theme and `demo unit <C|F|off>`
the temperatures in °C or °F, both without saving, and `tools/demo_sheet.py --theme` captures a
whole sheet (see [Serial console](#serial-console)). The `fonts` command checks the embedded Neon
fonts. They are VLW files made from OFL-licensed fonts by `tools/make_vlw.py`; the commands are in
`tools/fonts/README.md`, the licences in [Fonts and licences](#fonts-and-licences).

### Header

Left to right:

- **Clock:** amber `--:--` until the clock is valid.
- **WiFi icon:** grey when not connected; otherwise green at -60 dBm or stronger, amber from -72 up to
  (not including) -60, red below -72. While a setup page is open, HUD and Neon show `WEB SETUP` or `SETUP HOTSPOT` at the right of
  the header.
- **M:** MQTT, shown only when MQTT is enabled; green when connected, red when not.
- **Device battery:** the Core2's own battery with its percentage (`--` if unreadable). The icon and
  the percentage are green at 50 % or more, amber from 20 to 49 %, red below 20 % (the label colour
  when unreadable). A cyan bolt in front of it means USB power. Neon uses the same colours.
- **NO SD** in red when the card is missing or logging fails.
- **Right side:** busy text while the device works (`SCANNING...`, `READING <name>...`) in
  cyan; the menu name (`SETTINGS 1/2`, `ALERTS`, `PAIR`) on menus; on the overview `NET +x.x W`
  (the summed power of batteries with a fresh reading, in white; grey-blue when none has one);
  on a battery view its state label.

### Battery states

| Label | Meaning |
| --- | --- |
| `CHG` | charging, current at least 0.10 A |
| `DIS` | discharging, current at most -0.10 A |
| `IDLE` | current under 0.10 A |
| `LOW`, `CELL`, `TEMP`, `ALERT` | an [alert](#alerts) is active: SOC low, a cell or spread limit, too hot, anything else |
| `NO REPLY` | the No reply alert is active |
| `NO LINK` | the last reading is stale |
| `WAITING` | no reading yet |

Each battery's gauge, corner brackets, SOC %, segment bar and state label share one colour:

| Colour | When |
| --- | --- |
| green | SOC 50 % or more |
| amber | SOC under 50 % |
| red | any alert is active (`LOW` and the others above) |
| grey | `NO LINK` or `WAITING` |

Voltage, current, power and temperature are white (grey when the link is down; the
temperature red during a TEMP alert). On the cells page a cell's bar is green inside the
cell limits and red outside them.

The `BT` signal on each battery is blue at -75 dBm or stronger, amber from -88 up to (not
including) -75, red below -88, and `BT --` in grey when unknown.

### Charge and discharge mark

Every battery screen of HUD and Neon shows a large mark next to each battery's charge %, so a glance
tells which battery is discharging:

| Mark | When |
| --- | --- |
| ▲, steady | charging, current at least 0.10 A |
| ▼, blinking (1 s on, 1 s off) | discharging, current at most -0.10 A |
| none | idle, `NO LINK` or no reading yet |

The mark takes the battery's colour (the table above), so a low
battery that is discharging shows a red blinking ▼. Where it is:

- **HUD:** under the % in each gauge (2 batteries), under `SOC` (one battery), right of the % in the
  3-4 battery grid, after the title on the cells page.
- **Neon:** right of the big % (one battery), left of it (2 batteries), between the mini battery and
  the % (3-4 batteries), after the title on the cells page.

Meter shows it with the colour of the lamp, Nixie with the +/- tube and Matrix with the colour of the whole battery; none blinks.

The small `▲ CHG` / `▼ DIS` labels and Neon's state pill stay and do not blink (on the Neon
2-battery overview the pill shows `▼ DIS` / `▲ CHG` instead of the long word when the name would not
fit beside it). Screenshots taken with `shot` always show the ▼.

## Files on the SD card

- `bms-monitor/config.ini` — all settings; see [config.ini reference](#configini-reference).
- `bms-monitor/config.bak` — the previous `config.ini`, kept by the rules in
  [Card safety](#card-safety).
- `bms-monitor/logs/YYYY-MM-DD.csv` — one row per battery per reading, with a header row.
  Readings taken while the clock is not valid (system time before 2025-01-01, i.e. the
  RTC was never set) go to `bms-monitor/logs/unsynced.csv` instead.

## Graphs on a computer

`tools/graphs.py` turns the CSV logs into one self-contained HTML page (no network, no extra packages, Python 3.9+):

```sh
python3 tools/graphs.py                      # the card mounted under /Volumes/*/bms-monitor
python3 tools/graphs.py /Volumes/SD -o battery.html
python3 tools/graphs.py path/to/logs 2026-12-18.csv    # a logs folder or CSV files also work
```

The page shows summary tiles, SOC, current, voltage, cell spread and temperature charts with
range, battery and theme filters, hover readouts and a table view per chart, plus the latest cell
voltages. It reads the alert limits (`[alerts]`) and `temp_unit` (`[display]`) from `config.ini` and
draws the limits and temperatures to match; with no `config.ini` it uses the device defaults. No
other key is read, so the WiFi and MQTT passwords never reach the page. The tool only reads the
card and refuses an output path on it. A torn or garbled CSV row is skipped (the summary line says
how many). `logs/unsynced.csv` (readings from before the clock was set, so their times are wrong) is left
out unless you pass `--include-unsynced`. The default output is `bms-graphs.html` in the current folder.
Tests: `python3 -m unittest tools/test_graphs.py`.

## config.ini reference

Edit it on a PC; the device reads it at boot. Keys are case-insensitive. Lines starting with `;` or `#`
are comments; an inline comment needs a space before the `;`. The device rewrites the file when you change something on screen: it keeps
unknown keys and drops comments. Missing or unparsable values fall back to the default;
out-of-range numbers are clamped. Booleans accept `true/false`, `1/0`, `yes/no`, `on/off`.

```ini
[general]
interval_min = 5
timezone = PST8PDT,M3.2.0,M11.1.0
mute = false
touch_feedback = true

[display]
theme = hud
temp_unit = C
brightness = 60
dim_after_s = 120

[on_battery]
dim_after_s = 60
sleep_after_s = 180
read_min = 10
wake_screen = dim
tap_mg = 75

[alerts]
soc_low_pct = 20
cell_low_v = 3.00
cell_high_v = 3.65
cell_spread_mv = 100
temp_high_c = 50
missed_polls = 2

[wifi]
ssid1 = MyWifi
pass1 = MyPassword
ssid2 = OtherWifi
pass2 = OtherPassword

[mqtt]
enabled = false
host = 192.168.1.10
port = 1883
user =
pass =
on_battery = false

[battery1]
name = Garage
mac = aa:bb:cc:dd:ee:ff
addr_type = 0
```

`config.ini` and the copy in the device's flash (NVS) hold the WiFi and MQTT passwords in plaintext, so treat the SD card as secret. The device rewrites `config.ini` and keeps only the keys it knows: keys you add by hand inside a `[batteryN]` section are not kept.

| Section | Key | Default | Allowed |
| --- | --- | --- | --- |
| `general` | `interval_min` | 5 | minutes between readings on USB, 1-60 (the on-screen stepper offers 1, 2, 5, 10, 15, 30, 60) |
| `general` | `timezone` | `PST8PDT,M3.2.0,M11.1.0` | POSIX TZ string; empty keeps the default |
| `general` | `mute` | false | boolean; the Settings screen shows it as "Alert sound" |
| `general` | `touch_feedback` | true | boolean; each press gives a short buzz (Core2) or click (Tab5) |
| `display` | `theme` | `hud` | `hud`, `neon`, `meter`, `nixie` or `matrix`; anything else falls back to `hud` |
| `display` | `temp_unit` | `C` | `C` or `F` for the screens; anything else falls back to `C`. Logs, MQTT and the `temp_high_c` limit stay in °C |
| `display` | `brightness` | 60 | 5-100 (%) |
| `display` | `dim_after_s` | 120 | on USB; 0-86400; 0 = never dim |
| `on_battery` | `dim_after_s` | 60 | 0-86400; 0 = never dim |
| `on_battery` | `sleep_after_s` | 180 | 30-86400 |
| `on_battery` | `read_min` | 10 | minutes between readings on battery, 1-60 |
| `on_battery` | `tap_mg` | 75 | Tab5 only: the jolt that wakes it, 20-1000 mg; higher needs a firmer tap |
| `on_battery` | `wake_screen` | `dim` | the screen while it wakes to read: `dim` or `off` |
| `alerts` | `soc_low_pct` | 20 | 0-100 |
| `alerts` | `cell_low_v` | 3.00 | 2.0-4.5 |
| `alerts` | `cell_high_v` | 3.65 | 2.0-4.5 |
| `alerts` | `cell_spread_mv` | 100 | 5-1000 |
| `alerts` | `temp_high_c` | 50 | 0-100 |
| `alerts` | `missed_polls` | 2 | 1-20 |
| `wifi` | `ssid1`..`ssid8`, `pass1`..`pass8` | empty | up to 8 networks; an empty `ssidN` is skipped |
| `mqtt` | `enabled` | false | boolean |
| `mqtt` | `host` | empty | broker host name or IP |
| `mqtt` | `port` | 1883 | 1-65535 |
| `mqtt` | `user`, `pass` | empty | empty `user` means anonymous |
| `mqtt` | `on_battery` | false | boolean; allow WiFi and MQTT while on the internal battery |
| `battery1`..`battery4` | `mac` | none | BLE address; a section without `mac` is ignored, duplicates are dropped |
| `battery1`..`battery4` | `name` | the MAC | display name; edit it to rename a battery |
| `battery1`..`battery4` | `addr_type` | 0 | 0 = public, 1 = random |

## Card safety

The device keeps a copy of the settings in its internal flash (NVS) and uses it when the
card is missing. Rules, from `src/hw/SettingsStore.cpp` and `src/core/ConfigSource.cpp`:

- **Card missing at boot:** run from the flash copy (or defaults if there is none). Nothing
  is written to a card.
- **Change made on the device:** written to flash first and marked "not yet on the card",
  then written to the card. If the card is out, the mark stays.
- **Card back (at the next reading, or hold B):** the device remounts the card, renames the
  card's `config.ini` to `bms-monitor/config.bak` (replacing any older `config.bak`) and
  writes its own settings as the new `config.ini`. The device change wins; the card's old
  file is in `config.bak`.
- **Boot with an unsynced device change:** same result: flash copy wins, card file goes to
  `config.bak`.
- **Normal boot:** a readable `config.ini` with at least one section is used, and copied
  to flash.
- **Empty, unreadable or section-less `config.ini`:** renamed to `config.bak`, then replaced
  with the flash copy (or defaults when there is none). It is never overwritten silently.
- **No `config.ini` on the card:** the flash copy (or defaults) is written to the card.
- **First change after a boot that did not read the card's file:** the existing file is
  backed up to `config.bak` before it is replaced.
- Writes go to `config.tmp` and are renamed into place.

A change made with the card in is written to both places at once and does not create
`config.bak`. If both writes fail, the console prints `settings NOT saved`.

## Power

- **On USB:** the device stays awake and reads every `interval_min` minutes. The screen
  dims after `dim_after_s` without a touch and stays dim (it never turns off on its own). Dimming
  returns the display to the overview (menus close, a pending REMOVE is cancelled, pending settings are saved); the
  first touch on a dimmed screen only brightens it. With `dim_after_s = 0` the screen never dims, so nothing returns
  by itself. The old `off_after_s` setting is retired: a leftover
  `off_after_s` line is dropped from `config.ini` on the next save.
- **On the internal battery:** the `[on_battery]` settings apply. By default the screen dims after 1 min without a
  touch, the device sleeps after 3 min and reads every 10 min. It wakes on the timer for the next reading, or on a tap
  (Core2: a touch on the screen; Tab5: a tap or knock anywhere). A timer wake shows the screen dimmed, reads, logs,
  publishes if allowed, shows the new values for 5 s and goes back to sleep. With `wake_screen = off` the screen stays
  dark and it sleeps right after the reading. A tap or a new alert lights the screen and the sleep time starts again.
  It stays awake if a reading is less than 5 s away or a setup page is open.
- **Changing the times:** page 3 of Settings on the Core2, the POWER button in Settings on the Tab5, or `config.ini`.
- **Setup page:** while it is open (on your WiFi or as the hotspot), the setup screen replaces
  the screen's content; only CLOSE (middle button) acts.
- **USB detection:** on the Core2 v1 (AXP192) USB is the AXP192 ACIN input above 4 V. VBUS
  reads about 5 V even on battery, because the board's boost converter drives it
  (`src/hw/PowerManager.cpp`). Other PMICs use VBUS above 4 V (not verified on battery).
- **Plugging USB in does not wake a sleeping device.** On the Core2, the board routes only the touch
  interrupt (GPIO39) and the RTC interrupt to the ESP32. It wakes at the next scheduled
  reading or on a tap, then stays awake on USB.
- **Plugging in or unplugging** restarts the idle countdown.
- **Network on battery:** WiFi and MQTT run only when `[mqtt] enabled = true` and
  `on_battery = true` (`App::netAllowed()`). On USB they always run. Otherwise the clock
  runs from the RTC and the device does not publish.
- **Switching on** gives a short beep, unless sound is muted. Waking from sleep is silent.
- **Low battery:** on battery, 3 consecutive readings below 10 % (counted across wakes; within
  one awake session at least 10 s apart; USB or a reading of 10 % or more resets the count)
  show a draining battery with "Battery low - Plug me in" for 7 s, save pending settings and power off. Start it again with the power button.

## Alerts

Each battery is checked after every reading. An alert fires when its condition becomes true
and clears when the value moves back past the hysteresis margin, so it does not repeat while
the condition holds.

| Alert (label) | Fires when | Clears when |
| --- | --- | --- |
| SOC low | SOC < `soc_low_pct` (20 %) | SOC >= limit + 2 |
| Cell low | lowest cell < `cell_low_v` (3.00 V) | lowest cell >= limit + 20 mV |
| Cell high | highest cell > `cell_high_v` (3.65 V) | highest cell <= limit - 20 mV |
| Cells unbalanced | max - min cell > `cell_spread_mv` (100 mV) | spread <= limit - 20 mV |
| Too hot | highest temperature > `temp_high_c` (50 C) | temperature <= limit - 2 |
| No reply | `missed_polls` (2) failed readings in a row | the next successful reading |

Each reading tries a battery twice before it counts as missed. Cell alerts are skipped when a
reading has no cell data.

- A new alert vibrates for 0.7 s and beeps twice (2200 Hz). It sounds once per crossing, and
  once per reading at most, however many alerts fired. A new alert also counts as activity and
  wakes the screen.
- Settings (page 2) → "Alert sound" off (`mute = true`) silences the buzz and beep. The alert still
  shows on screen. The `buzz` console command always sounds.
- Limits can be changed in Settings (page 2) → Alerts or in `config.ini`.

## MQTT

Device id `<device>` is the last three bytes of the ESP32 MAC in hex (6 characters).
`<mac>` is the battery's BLE address without colons, lower case. All messages are retained.

- `bms-monitor/<device>/status` — `online` / `offline`. `offline` is the last-will message
  and is also sent on a clean disconnect (before deep sleep).
- `bms-monitor/<device>/<mac>/state` — JSON: `time`, `voltage_v`, `current_a`, `power_w`,
  `soc_pct`, `soh_pct`, `remaining_ah`, `full_ah`, `cycles`, `t1_c`..`t4_c`, `t_ambient_c`,
  `t_mos_c`, `cell_count`, `cell_min_v`, `cell_max_v`, `cell_spread_mv`, `cells` (array of
  volts). The three `cell_*` summary keys appear only when `cell_count` > 0. It has no battery name, MAC or status field. Only fresh readings are published.
- Home Assistant discovery under `homeassistant/sensor/bms_<mac>/<key>/config`; each battery
  appears as its own device `bms_<mac>` with one sensor per value and per cell.
- Each sensor sets `expire_after` to 3 x `interval_min` (in seconds; with `[mqtt] on_battery = true` 3 x the longer of `interval_min` and `read_min`). Home Assistant marks it
  unavailable when no state arrives for that long. That is a timeout, not a count of
  missed readings. Discovery is re-sent on each MQTT connect, so a changed interval takes
  effect then.

## Serial console

115200 baud. `help` lists the commands:

| Command | Does |
| --- | --- |
| `status` | wake reason, firmware, SD / WiFi / MQTT state, USB, battery %, next poll, heap, render times of the last 16 full frames (`frame last/max N/M ms`), of the Tab5's once-a-second partial frames (`tick last/max N/M ms`) and of the last 16 Neon pulse-only frames (`pulse last/max N/M ms`), per-battery readings and alerts |
| `poll` | read all batteries now |
| `tap <x> <y>` | tap that point of the screen, as a finger would (debug) |
| `shot` | dump the screen (used by `tools/screenshot.py`); refused while a setup page is open. Drawn with the ▼ shown and the Neon pulse at its resting level (or the `demo pulse` level), so the same screen gives the same picture |
| `shot raw` | dump the screen as the last frame left it, without drawing a new one (refused while a setup page is open); it first prints `shot raw: last frame full` (or `pulse-only`) and that frame's pulse level (`-1`: the resting level). Checks the Neon pulse-only frames (debug) |
| `portal [off]` | open the setup hotspot; `off` closes the setup page |
| `web` | open the setup page on your WiFi (prints `web: not on WiFi` and opens nothing when not connected) |
| `buzz` | sound the alert (ignores mute) |
| `touch` | the touch feedback once: a buzz or a click (ignores the setting) |
| `power` | raw power readings: PMIC type, USB, VBUS, battery, AXP192 ACIN/VBUS (debug) |
| `power sim <0-100\|off>` | only the low-battery rule sees "on battery at N %" (debug): on USB too, so it shows the low-battery screen after ~20 s and then powers off; the device never deep-sleeps on real USB, and dimming, status bar and MQTT keep the real values. Not saved, not kept over deep sleep or reboot; `off` ends it and resets the count |
| `power screen` | shows the low-battery screen for 7 s, then restarts (debug) |
| `log [file]` | list the log files on the SD card, or print one (e.g. `log 2026-12-17.csv`) |
| `sleep <s>` | deep sleep for 1-86400 s through the battery sleep path (debug) |
| `reboot` | save pending settings and restart |
| `demo <0-4\|off>` | show 0-4 fake batteries for screenshots (`demo 0`: none, the `NO BATTERIES PAIRED` screen); no polling, so nothing is logged or published, and Pair, Remove and Network are blocked (debug). `demo off` also ends `demo banner` and `demo pulse` |
| `fonts` | check the embedded Neon fonts: glyph count and height of each, or `fallback` for a font that did not load and is drawn in the built-in 8x16 font (debug) |
| `splash [text]` | show the [startup screen](#startup-screen) with that step text (default `Starting`) for 15 s; the screen does not redraw meanwhile and `shot` dumps it; any touch or button ends it (debug, for screenshots) |
| `demo theme <hud\|neon\|meter\|nixie\|matrix\|off>` | draw in that theme until `demo theme off` or a restart; not saved (debug, for screenshots) |
| `demo unit <C\|F\|off>` | show temperatures in that unit until `demo unit off` or a restart; not saved (debug, for screenshots). While it is on, the Settings Temperature row shows the override, and a tap there saves the unit and ends the override |
| `demo banner <on\|home\|off>` | draw the setup screen with placeholders (`on`: the hotspot; `home`: the page on your WiFi at `192.168.1.50`; password or code `00000000`), without starting a server or changing WiFi, until `demo banner off`, CLOSE (the middle button), `demo off` or a restart; it never shows a real secret. Never commit its screenshot (debug) |
| `demo pulse <0-255\|off>` | hold the Neon charging pulse at that level (0 unlit, 255 fully lit) until `demo pulse off`, the next `demo <0-4\|off>` or a restart (debug, for screenshots) |
| `ui ...` | jump the screen: `ui view <n> [cells]`, `ui settings <0\|1>`, `ui alerts`, `ui pair`; `ui unit <C\|F>` and `ui theme <hud\|neon\|meter\|nixie\|matrix>` change the setting and save it to `config.ini`, ending a `demo unit` or `demo theme` (debug) |

Opening the serial port resets the Core2. Anything that depends on the boot or on an earlier
command must run in one `serial_cmd.py` call: `--listen` waits for the boot first, then each
command is sent with `--wait` seconds of reading after it.

```bash
PY=/opt/homebrew/opt/platformio/libexec/bin/python
PORT=/dev/cu.usbserial-XXXX

# serial_cmd.py PORT [--reset] [--listen S] [--wait S] "cmd" ["cmd" ...]
$PY tools/serial_cmd.py $PORT --listen 5 --wait 3 "status" "poll" "status"

# screenshot.py PORT OUT.png [--listen S] [--wait S] ["cmd" ...]
# Waits --listen s for boot (default 4), runs each command, then sends "shot".
$PY tools/screenshot.py $PORT screen.png --listen 5 --wait 3 "poll"
```

`serial_cmd.py` defaults: `--wait 3`, `--listen 0`. `--reset` pulses RTS to reset the board
first. `screenshot.py` defaults: `--listen 4`, `--wait 2`; it prints device output to stderr.

`tools/demo_sheet.py` captures the empty overview (`demo 0`) plus eight demo screens (`demo 1`..`demo 4`,
single views, cells page) and lays them out as one labelled PNG, such as
`docs/designs/hud-demo-screens.png`. All shots are taken in ONE serial session, so the Core2
restarts once: the script waits `--listen` seconds (default 10) for the boot, then sends each
shot's commands and `shot` (with several themes, each theme's shots in turn). It ends with `ui view 0` and
`demo off` (and `demo theme off` after `--theme`) and closes the port, so the device is back on
its real batteries and its saved theme without another restart. Options:

- `--only a,b,...`: take only these shots; besides the nine sheet shots (`empty`, `demo1`..`demo4`,
  `view2`..`view4`, `cells`) there are extra shots `pulse2` (`demo1` with the Neon pulse held fully
  lit by `demo pulse 255`; `shot` draws `demo1` at the resting level), `settings0`, `settings1`,
  `alerts`, `pair` and `splash` (the startup screen, held
  15 s by `splash Joining WiFi`; the device goes back to its view when the 15 s are up), which are
  never on the sheet. No shot shows the setup screen. The sheet is written only when all nine sheet
  shots were taken, and the output PNG may be left out with `--only`.
- `--screens DIR`: keep the individual PNGs (`<shot>.png`) in DIR.
- `--theme hud|neon|meter|nixie|matrix`: draw the shots in that theme (`demo theme`, not saved); the sheet
  title names the theme unless `--title` is given. A comma-separated list (`--theme hud,neon,meter`)
  takes every theme's shots in the same session; it needs `--screens DIR`, writes
  `DIR/<theme>/<shot>.png` and lays out no sheet (use `--from DIR/<theme>` afterwards).
- `--from DIR`: lay out PNGs already captured in DIR instead of capturing.
- `--listen S` (default 10), `--wait S` after each command (default 2), `-v` to echo the device
  output (lines that may hold a password are hidden).

Reference screens per theme are kept in `docs/screens/<theme>/`. Each demo shot starts with
`demo N` and `shot` draws the ▼ and the Neon pulse the same way every time, so two captures of the
same demo screen differ only in the header (clock, device battery, next poll, WiFi and MQTT state).
It needs pyserial and Pillow:

```bash
python3 -m venv .venv && .venv/bin/pip install pyserial pillow
.venv/bin/python tools/demo_sheet.py $PORT docs/designs/hud-demo-screens.png
.venv/bin/python tools/demo_sheet.py $PORT --theme neon --only demo2,settings0 --screens shots --listen 12
.venv/bin/python tools/demo_sheet.py $PORT --theme hud,neon,meter --screens shots --listen 12
.venv/bin/python tools/demo_sheet.py --from DIR out.png   # lay out PNGs already captured in DIR
```

The tool's own checks run without a device:
`.venv/bin/python tools/test_demo_sheet.py` (also `tools/test_make_splash.py`, `tools/test_make_vlw.py`).

## Fonts and licences

The smooth fonts (Neon, Meter and Nixie, and all themes on the Tab5) are subsets of five fonts under the SIL Open Font License 1.1 (OFL), converted to
VLW by `tools/make_vlw.py`. The original TTFs and their licence texts are in `tools/fonts/`; the
subsets are in `src/ui/fonts/*.h` and `src/ui/wide/fonts/*.h` and so in the firmware.

| Font | Copyright (from its licence text) | Reserved Font Name |
| --- | --- | --- |
| Orbitron, weights 500 (Tab5) and 700 | 2018 The Orbitron Project Authors | `Orbitron` |
| Rajdhani Bold | 2014 Indian Type Foundry | none |
| Josefin Sans | 2010 The Josefin Sans Project Authors | `Josefin Sans` |
| Barlow Condensed SemiBold | 2017 The Barlow Project Authors | none |
| Share Tech Mono (Tab5) | 2012 Carrois Type Design, Ralph du Carrois | `Share` |

What the OFL 1.1 text says for these subsets if the firmware is distributed:

- The subsets are Modified Versions: the licence counts deleting components and changing formats
  as modifications.
- They may be bundled, redistributed and sold with software, but not sold by themselves
  (conditions 1 and 2), and they stay under the OFL (condition 5).
- Each copy must contain the copyright notice and the licence, as stand-alone text files, readable
  headers or metadata the user can easily view (condition 2): ship `OFL-Orbitron.txt`, `OFL-Rajdhani.txt`,
  `OFL-BarlowCondensed.txt` and `OFL-JosefinSans.txt` from `tools/fonts/` with a firmware binary, and also
  `OFL-ShareTechMono.txt` with the Tab5's.
- No Modified Version may use a Reserved Font Name without written permission from the copyright
  holder; this applies only to the primary font name as presented to the users (condition 3). So,
  without that permission, the Orbitron subsets must not be presented to users as "Orbitron". The
  VLW data has no font-name field and the screen shows no font names; the name appears in source
  file names, identifiers and comments, and in the serial line of a font that fails to load, which
  say which font a subset was made from. Rajdhani declares no Reserved Font Name.
- The copyright holders' and authors' names may not promote a Modified Version, except to
  acknowledge their contribution (condition 4).

For anything beyond the licence text, see the OFL FAQ (http://scripts.sil.org/OFL); this note is not
legal advice.

## Restore the factory firmware

The original flash is in `firmware-backup/` (not in git; checksum in `SHA256SUMS`):

```bash
esptool --port /dev/cu.usbserial-XXXX --baud 230400 write-flash 0 firmware-backup/core2-factory-20261217.bin
esptool --port /dev/cu.usbmodemXXXX --baud 1500000 write-flash 0 firmware-backup/tab5-original-20261228.bin   # Tab5
```

The Tab5 file does not cover its ESP32-C6, which was updated from ESP-Hosted 1.4.1 to 2.13.1 on 2026-12-28.

## Protocol reference

`tools/bms_scanner.py` and `tools/eco_worthy_monitor.py` are the original desktop
scripts; `tools/capture_frames.py` records raw frames, and `tools/captures/` holds the
frames the unit tests use.
