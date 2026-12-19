# M5 Core2 BMS Monitor — Design

Date: 2026-12-17 · Status: approved

## Purpose

A pocket device that finds Eco-Worthy batteries over Bluetooth, lets the user pair
them, and shows each battery's status every N minutes. It logs every reading to the
SD card and, when enabled, publishes it to Home Assistant over MQTT.

It replaces the desktop scripts `bms_scanner.py` and `eco_worthy_monitor.py`, which
stay in `tools/` as the protocol reference.

## Hardware

M5Stack Core2: ESP32-D0WDQ6-V3, 16 MB flash, 8 MB PSRAM, 320×240 capacitive
touchscreen with three touch buttons below it, power-management IC, 390 mAh cell,
RTC (BM8563), vibration motor, speaker, microSD slot, IMU and microphone.

| Part | Role |
|---|---|
| BLE | Scan and pair; connect to each battery per poll, then disconnect, so the phone app can still connect between polls |
| WiFi | MQTT, captive portal, NTP |
| RTC | Timestamps, clock, wake-up timer; keeps time asleep and unplugged; set from NTP whenever WiFi is up |
| Power IC | Detects USB unplug (switches power modes); reports the device's own battery |
| Touch + buttons | All navigation |
| Vibration + speaker | Alerts |
| SD card | `config.ini` and CSV logs |

The IMU and microphone go unused in this version.

## Toolchain

PlatformIO, Arduino framework, board `m5stack-core2`, 16 MB partition table.
Upload at 230400 baud: on this Mac the Core2's USB-serial chip corrupts reads at
460800 and above.

Libraries: M5Unified (with M5GFX), NimBLE-Arduino 2.x (half the RAM of Bluedroid,
which matters with WiFi and BLE running together), PubSubClient, ArduinoJson 7, and
the core's WiFi, WebServer, DNSServer, SD and Preferences.

## Protocol (Eco-Worthy BMS)

Service `00000001-0000-1000-8000-00805f9b34fb`; write to characteristic `…0002`,
notifications on `…0003`. Batteries advertise as `ECO` + four hex digits
(`ECO1A2B`, `ECO3C4D`) with service UUIDs `ff00` and `0001`.

Frame: `AA cmd len payload[len] cs_lo cs_hi`, where `cs` is the 16-bit sum of
`cmd`, `len` and the payload, little-endian. A request has an empty payload.

| Cmd | Reply |
|---|---|
| `0x00` | Handshake; the battery echoes `aa00000000` |
| `0x21` | 26-byte payload: `int32` mV, `int32` mA, `u8` SOC %, `u8` SOH %, `int32` remaining mAh, `int32` full mAh, `u16` cycles, then 6 temperature bytes in °C (T1–T4, ambient, MOS) |
| `0x22` | 48-byte payload: 24 × `u16` mV; unused cells read 0 |

A poll sends `0x00`, `0x21` and `0x22` in turn, waiting up to 3 s for each reply.
A reply may span several notifications, so the client reassembles frames by length
and verifies the checksum.

Captured on 2026-12-17 (test fixtures in `test/fixtures/`):

| | `0x21` reply | Decoded |
|---|---|---|
| ECO1A2B | `aa211a26340000000000006364b24d0000204e00000000151a1a1a161a5c03` | 13.350 V, 0 A, 99 %, 100 %, 19.89/20.00 Ah, 0 cycles, 21/26/26/26/22/26 °C |
| ECO3C4D | `aa211a94340000000000006364bc4d0000204e00000000151a1a1a161ad403` | 13.460 V, 0 A, 99 %, 100 %, 19.90/20.00 Ah |

Cells: ECO1A2B 3.332/3.345/3.343/3.331 V; ECO3C4D 3.374/3.373/3.368/3.347 V.
Both packs are 4S LiFePO4, 20 Ah.

Assumptions to confirm on real data:
- Positive current means charging. Check under a load.
- Temperatures are signed bytes, so −5 °C reads `0xFB`. Check in cold weather.

## Architecture

Modules marked *pure* contain no hardware calls and run under unit tests on the Mac.

| Module | Job |
|---|---|
| `EcoWorthyProtocol` *pure* | Build and verify frames; reassemble chunks; decode `0x21` and `0x22` into `BatteryReading` |
| `BmsClient` | Connect to one battery, run the poll, disconnect; return a reading or an error |
| `BmsScanner` | Scan for 6 s; list Eco-Worthy devices with RSSI; offer a "show all" toggle |
| `Ini` *pure* | Parse and write INI text; keeps section and key order, and unknown keys |
| `Settings` *pure* | Typed settings mapped to and from `Ini`; WiFi list add/update/replace rules |
| `SettingsStore` | Load and save `config.ini` on SD, mirrored to NVS |
| `WifiManager` | Join the strongest known network; fall back to the portal |
| `Portal` | Setup hotspot, DNS catch-all, web form |
| `TimeSync` | NTP → RTC when online; RTC → system clock at boot |
| `MqttPublisher` | Home Assistant discovery and state messages |
| `MqttPayloads` *pure* | Build discovery and state JSON |
| `CsvLogger` | Append rows to the daily file |
| `CsvFormat` *pure* | Header and row text |
| `AlertEngine` *pure* | Compare readings with limits; fire once per crossing; clear with hysteresis |
| `Notifier` | Vibrate and beep, unless muted |
| `PowerManager` | USB vs battery, screen dim and off, deep sleep |
| `ui/*` | Screens and status bar |
| `App` | Poll cycle; wires the modules together |

## Behaviour

### Poll cycle

Every N minutes (default 5, range 1–60), and on "Refresh now":

1. Read each paired battery in turn: connect (15 s timeout), send `0x00`, `0x21`,
   `0x22`, disconnect. Retry a failed battery once.
2. Update the screen.
3. Evaluate alerts.
4. Append one CSV row per battery.
5. Publish to MQTT if enabled and connected.

The next poll starts N minutes after the previous one started. A cycle that runs
longer than N (four unreachable batteries can take two minutes) delays the next poll
until it finishes; polls never overlap.

### Power

On USB power the device runs continuously. The screen dims after 2 minutes idle and
turns off after 10; a touch wakes it.

On battery, after each poll and 30 s without a touch, the device deep-sleeps until the
next poll. The RTC timer or a touch wakes it. CSV logging continues; MQTT is skipped
unless `mqtt.on_battery = true`. Below 10 % device battery the device shows
"Plug me in" and powers off.

Plugging USB back in returns the device to continuous mode at its next wake.

### Screens

- **Status bar** (top, every screen): clock, WiFi and MQTT icons, device battery,
  countdown to the next poll.
- **Home**: up to 4 battery cards: name, SOC bar, voltage, current with a
  charge/discharge arrow, power, and the age of the reading. One battery fills the
  screen; two stack; three or four form a 2×2 grid. The card turns red with the reason
  when an alert is active, and grey when the reading is stale.
- **Detail** (tap a card): every field, a bar chart of cell voltages with min and max
  highlighted, cell spread, temperatures, and a Remove button.
- **Pair**: scan, then tap a battery to add it. It takes its BLE name (`ECO1A2B`),
  which matches the serial-number label on the battery, so the screen and the label
  agree. Saved batteries are marked. A different name can be set in `config.ini`.
- **Settings**: poll interval, MQTT on/off, mute, brightness, alert limits (+/−),
  "Network setup" (starts the portal), firmware version.

Touch buttons: A = Home/Back, B = Refresh now, C = Settings.

### Alerts

Defaults, all editable on the device and in `config.ini`:

| Condition | Default |
|---|---|
| SOC low | < 20 % |
| Cell low | < 3.00 V |
| Cell high | > 3.65 V |
| Cell spread | > 100 mV |
| Temperature high | > 50 °C |
| No reply | 2 polls in a row |

An alert fires once, when a battery first crosses a limit: the card turns red, the
motor vibrates for 300 ms and the speaker beeps twice, unless muted. It clears only
after the value returns inside the limit by a margin (2 % SOC, 20 mV, 2 °C), which
stops a value near the limit from firing repeatedly.

## Data

### SD card layout

```
/bms-monitor/config.ini
/bms-monitor/logs/2026-12-17.csv
```

Other files on the card are left alone.

### config.ini

`config.ini` is the single source of truth. The device writes every change back to it
and mirrors it to NVS. At boot an SD copy wins over NVS, because the user may have
edited it on a PC. If the card holds no `config.ini`, the device writes one from NVS
or from defaults. The device rewrites the file in a fixed layout: it keeps unknown
keys but drops comments.

```ini
[general]
interval_min = 5
timezone = PST8PDT,M3.2.0,M11.1.0   ; POSIX TZ string
mute = false

[display]
brightness = 60        ; percent
dim_after_s = 120
off_after_s = 600

[alerts]
soc_low_pct = 20
cell_low_v = 3.00
cell_high_v = 3.65
cell_spread_mv = 100
temp_high_c = 50
missed_polls = 2

[battery1]
name = ECO1A2B
mac = aa:bb:cc:dd:ee:ff
addr_type = 0          ; 0 public, 1 random

[wifi]
ssid1 = Home
pass1 = secret

[mqtt]
enabled = false
host =
port = 1883
user =
pass =
on_battery = false
```

Battery sections run `battery1` to `battery4`; WiFi entries run `ssid1`/`pass1` to
`ssid8`/`pass8`.

### WiFi

On a cold boot (power-on or reset) the device scans and joins the strongest known
network, for NTP and MQTT. If no networks are saved, or none connects within 20 s, it
starts the captive portal. Monitoring keeps running while the portal is open. The
Settings screen can also start the portal at any time.

A wake from deep sleep never starts the portal. It joins WiFi only when
`mqtt.on_battery = true`. While on USB, a dropped connection is retried before each
MQTT publish.

The portal runs a hotspot named `BMS-Monitor-Setup` with a web form for one WiFi
network and the MQTT settings. Saving a known SSID updates its password; saving a new
SSID takes the first free slot. When all 8 slots are full, the form lists them and
asks which to replace. The portal closes after saving or after 10 minutes.

### CSV log

One file per local day: `/bms-monitor/logs/YYYY-MM-DD.csv`. One row per battery per
poll. Columns:

```
time,battery,mac,status,voltage_v,current_a,power_w,soc_pct,soh_pct,
remaining_ah,full_ah,cycles,t1_c,t2_c,t3_c,t4_c,t_ambient_c,t_mos_c,
cell_count,cell_min_v,cell_max_v,cell_spread_mv,cell1_v,…,cell16_v
```

`time` is ISO 8601 local time with offset, such as `2026-12-17T17:05:00-08:00`.
`status` is `ok` or a short error (`timeout`, `not_found`, `bad_checksum`); failed rows
leave the value columns empty. If the RTC has never been set, rows go to
`logs/unsynced.csv`.

### MQTT and Home Assistant

- Device status: `bms-monitor/<device_id>/status`, `online`/`offline`, retained, also
  the last-will message. `<device_id>` comes from the ESP32 MAC.
- State per battery: `bms-monitor/<device_id>/<mac>/state`, one retained JSON object
  per poll with every field of a CSV row.
- Discovery: `homeassistant/sensor/bms_<mac>/<field>/config`, retained. Each battery
  is its own HA device (manufacturer ECO-WORTHY, model BMS). Sensors: voltage, current,
  power, SOC, SOH, remaining Ah, full Ah, cycles, six temperatures, cell min/max/spread,
  and one sensor per cell present. Each sensor sets `expire_after` to three poll
  intervals, so HA shows it unavailable when readings stop.

## Errors

| Case | Behaviour |
|---|---|
| Battery does not reply | Retry once; card shows the last good reading in grey with its age; CSV row with error status; alert after `missed_polls` |
| Bad checksum or short frame | Treated as no reply; logged to serial |
| No SD card | Run from NVS; status bar shows `NO SD` |
| SD write fails | Status bar shows `NO SD`; remount and retry on the next poll |
| Settings changed while the card is missing or unwritable | Saved to NVS and marked pending; when the card is back, the device's copy is written to `config.ini` and the card's previous file is kept as `config.bak` |
| `config.ini` empty or unreadable | Kept as `config.bak`; the NVS copy (or defaults) is used and written back as a fresh `config.ini` |
| WiFi down | Skip MQTT; retry at the next poll |
| MQTT broker unreachable | Skip; status bar shows MQTT off; retry at the next poll |
| RTC never set | Clock shows `--:--` and a warning until NTP sets it |
| More than 4 batteries | Pair screen disables adding |

## Testing

PlatformIO `native` environment with Unity, on the Mac:

- Protocol: build and verify frames; reassemble from 20-byte chunks (ESP32 default
  MTU); decode the captured fixtures; reject bad checksums and short frames.
- INI: parse, write, round-trip, unknown keys kept.
- Settings: defaults, mapping, clamping, the WiFi add/update/replace rules.
- Alerts: each limit, firing once, hysteresis, missed polls.
- CSV: header and row text, empty values on error.
- MQTT payloads: discovery and state JSON.

On the device, a checklist: pair both batteries, see live values, change the interval,
trigger an alert by lowering a limit, check CSV files on a PC, connect WiFi through
the portal, see sensors in Home Assistant, unplug USB and watch the device sleep and
wake.

## Out of scope

Trend graphs (the CSV log feeds them later), a combined bank view, OTA updates,
renaming batteries on the device, and the IMU and microphone.
