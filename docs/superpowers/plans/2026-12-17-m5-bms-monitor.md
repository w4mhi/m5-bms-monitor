# M5 Core2 BMS Monitor Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Firmware for an M5Stack Core2 that pairs Eco-Worthy batteries over BLE, reads them every N minutes, shows them on a touch UI, logs CSV to SD, and publishes to Home Assistant over MQTT.

**Architecture:** Pure C++ logic (protocol, INI, settings, alerts, CSV, MQTT payloads, portal page) lives in `src/core/` with no Arduino includes and is unit-tested on the Mac (`pio test -e native`). Thin hardware wrappers live in `src/hw/`, screens in `src/ui/`, and `src/App.*` wires them into a poll loop with deep sleep on battery. Hardware tasks are verified on the device through a serial console.

**Tech Stack:** PlatformIO 6.2, espressif32 platform 9.0.0 (Arduino-ESP32 core 4.0.0), M5Unified 0.3.1 / M5GFX 0.3.1, NimBLE-Arduino 2.6.0, PubSubClient 2.8.0, ArduinoJson 7.4.3, Unity (native tests).

Spec: `docs/superpowers/specs/2026-12-17-m5-bms-monitor-design.md`

## Global Constraints

- Board `m5stack-core2`, partitions `default_16MB.csv`, upload at **230400 baud** (460800 and above corrupt transfers on this Mac).
- Serial port: `/dev/cu.usbserial-XXXX`. Serial helper Python: `/opt/homebrew/opt/platformio/libexec/bin/python` (has pyserial).
- Shell shorthands used in on-device steps (run once per shell):
  `export PORT=/dev/cu.usbserial-XXXX PY=/opt/homebrew/opt/platformio/libexec/bin/python SHOTS=/tmp`
- `src/core/` must not include Arduino, M5 or NimBLE headers; it builds under `-std=gnu++17` on Apple clang.
- BLE: service `00000001-0000-1000-8000-00805f9b34fb`, write `…0002`, notify `…0003`. Frame `AA cmd len payload cs_lo cs_hi`, `cs` = 16-bit sum of cmd, len and payload. Poll = `0x00`, `0x21`, `0x22`, 3 s reply timeout each, 15 s connect timeout, one retry per battery.
- Max 4 batteries, max 8 WiFi networks. Interval default 5 min, range 1–60.
- Defaults: timezone `PST8PDT,M3.2.0,M11.1.0`; brightness 60 %, dim after 120 s, off after 600 s; alerts SOC < 20 %, cell < 3.00 V, cell > 3.65 V, spread > 100 mV, temp > 50 °C, 2 missed polls; alert clear margins 2 % SOC, 20 mV, 2 °C.
- SD paths: `/bms-monitor/config.ini`, `/bms-monitor/logs/YYYY-MM-DD.csv`, `/bms-monitor/logs/unsynced.csv`. Leave other files on the card alone.
- Captive portal SSID `BMS-Monitor-Setup`, closes after saving or after 10 minutes. Only cold boots and the Settings screen start it.
- Battery name defaults to its BLE name (`ECO1A2B`), which matches the serial label on the battery.
- MQTT topics: `bms-monitor/<device_id>/status`, `bms-monitor/<device_id>/<mac_no_colons>/state`, discovery `homeassistant/sensor/bms_<mac_no_colons>/<key>/config`.
- On battery: deep sleep after a poll plus 30 s idle; wake on timer or touch; MQTT only if `mqtt.on_battery`. Below 10 % device battery: show "Battery low - plug me in" and power off.
- Every commit message ends with a `Co-Authored-By: Claude <model> <noreply@anthropic.com>` trailer naming the Claude model that wrote the commit (the plan's examples show Opus 5.5).

## File Map

```
platformio.ini
src/core/BatteryReading.h        reading struct + cell/temperature helpers
src/core/EcoWorthyProtocol.h/.cpp frames, reassembly, decoding, name filter
src/core/Ini.h/.cpp              INI parse/serialize, keeps unknown keys
src/core/Settings.h/.cpp         typed settings <-> Ini, battery and WiFi list rules
src/core/AlertEngine.h/.cpp      limit checks, fire-once, hysteresis
src/core/CsvFormat.h/.cpp        CSV header/rows, ISO time, daily file name
src/core/TextFormat.h/.cpp       "3 min ago"
src/core/MqttPayloads.h/.cpp     HA discovery + state JSON
src/core/PortalPage.h/.cpp       portal HTML + form handling
src/hw/Console.h/.cpp            serial command console
src/hw/BmsClient.h/.cpp          one BLE poll of one battery
src/hw/BmsScanner.h/.cpp         BLE scan for batteries
src/hw/SettingsStore.h/.cpp      config.ini on SD + NVS mirror
src/hw/CsvLogger.h/.cpp          append rows to the daily CSV
src/hw/TimeSync.h/.cpp           RTC <-> system clock, NTP
src/hw/WifiManager.h/.cpp        join the strongest known network
src/hw/Portal.h/.cpp             hotspot + DNS + web server
src/hw/MqttPublisher.h/.cpp      PubSubClient wrapper
src/hw/Notifier.h/.cpp           vibrate + beep
src/hw/PowerManager.h/.cpp       USB detection, screen dimming, deep sleep
src/hw/Screenshot.h/.cpp         dump the screen over serial
src/ui/Theme.h                   colours
src/ui/UiTypes.h                 screen/action enums, view model
src/ui/Ui.h/.cpp                 canvas, hit areas, status bar, widgets
src/ui/HomeScreen.cpp            battery cards
src/ui/DetailScreen.cpp          one battery in full
src/ui/PairScreen.cpp            scan + add
src/ui/SettingsScreen.cpp        settings + alert limits
src/App.h/.cpp                   poll loop, power, network, retained state, console
src/AppUi.cpp                    input, actions, view model
src/main.cpp                     bring-up console (Tasks 8-13), then App (Task 14)
test/fixtures/frames.h           real frames captured 2026-12-17
test/test_*/test_main.cpp        native unit tests
tools/serial_cmd.py              send console commands
tools/screenshot.py              save the device screen as PNG
README.md
```

---

### Task 1: Toolchain and protocol decoder

**Files:**
- Modify: `platformio.ini`
- Create: `src/core/BatteryReading.h`, `src/core/EcoWorthyProtocol.h`, `src/core/EcoWorthyProtocol.cpp`
- Test: `test/fixtures/frames.h`, `test/test_protocol/test_main.cpp`

**Interfaces:**
- Produces: `bms::BatteryReading` (fields `voltage_v, current_a, power_w, soc_pct, soh_pct, remaining_ah, full_ah, cycles, temps_c[6], cell_count, cells_mv[24]`; methods `cellMinMv(), cellMaxMv(), cellSpreadMv(), maxTempC()`), constants `bms::kMaxCells=24`, `bms::kTempCount=6`.
- Produces: namespace `bms::proto`: `kServiceUuid, kWriteUuid, kNotifyUuid`, `kCmdHandshake=0x00, kCmdInfo=0x21, kCmdCells=0x22`, `std::vector<uint8_t> buildRequest(uint8_t)`, `enum class ParseStatus {Ok, Incomplete, BadHeader, BadChecksum}`, `struct Frame {uint8_t cmd; std::vector<uint8_t> payload;}`, `ParseStatus parseFrame(const uint8_t*, size_t, Frame&)`, `bool decodeInfo(const std::vector<uint8_t>&, BatteryReading&)`, `bool decodeCells(const std::vector<uint8_t>&, BatteryReading&)`, `bool looksLikeEcoWorthy(const std::string& name, bool advertisesService)`, `class FrameAssembler {reset(); feed(const uint8_t*, size_t); complete(); result(Frame&); size();}`.
- Produces: `test/fixtures/frames.h` with `fixtures::kInfo1A2B, kCells1A2B, kInfo3C4D, kCells3C4D`, `fixtures::hex(std::string)`.

- [ ] **Step 1: Pin the toolchain in `platformio.ini`** (replace the whole file)

```ini
[platformio]
default_envs = core2

[env]
build_flags = -DFW_VERSION=\"0.1.0\"

[env:core2]
platform = espressif32@9.0.0
board = m5stack-core2
framework = arduino
board_build.partitions = default_16MB.csv
upload_speed = 230400
monitor_speed = 115200
monitor_filters = esp32_exception_decoder
build_unflags = -DCORE_DEBUG_LEVEL=0  ; the framework hard-codes 0; replace it instead of redefining
build_flags =
    ${env.build_flags}
    -DCORE_DEBUG_LEVEL=2
lib_deps =
    m5stack/M5Unified@0.3.1
    h2zero/NimBLE-Arduino@2.6.0
    knolleary/PubSubClient@2.8.0
    bblanchon/ArduinoJson@7.4.3

[env:native]
platform = native
test_framework = unity
test_build_src = yes
build_src_filter = -<*> +<core/>
build_flags =
    ${env.build_flags}
    -std=gnu++17
    -Isrc
    -Isrc/core
lib_deps =
    bblanchon/ArduinoJson@7.4.3
```

- [ ] **Step 2: Write the fixtures** — `test/fixtures/frames.h`

```cpp
#pragma once
#include <cstdint>
#include <string>
#include <vector>

// Captured from the real batteries on 2026-12-17 (tools/captures/2026-12-17.json).
namespace fixtures {
inline const char* kInfo1A2B = "aa211a26340000000000006364b24d0000204e00000000151a1a1a161a5c03";
inline const char* kCells1A2B =
    "aa2230040d110d0f0d030d"
    "0000000000000000000000000000000000000000"
    "0000000000000000000000000000000000000000"
    "ad00";
inline const char* kInfo3C4D = "aa211a94340000000000006364bc4d0000204e00000000151a1a1a161ad403";
inline const char* kCells3C4D =
    "aa22302e0d2d0d280d130d"
    "0000000000000000000000000000000000000000"
    "0000000000000000000000000000000000000000"
    "1c01";

inline std::vector<uint8_t> hex(const std::string& s) {
  std::vector<uint8_t> out;
  for (size_t i = 0; i + 1 < s.size(); i += 2)
    out.push_back(static_cast<uint8_t>(std::stoul(s.substr(i, 2), nullptr, 16)));
  return out;
}
}  // namespace fixtures
```

- [ ] **Step 3: Write the failing tests** — `test/test_protocol/test_main.cpp`

```cpp
#include <unity.h>
#include <algorithm>
#include "../fixtures/frames.h"
#include "core/EcoWorthyProtocol.h"

using namespace bms;
using namespace bms::proto;

void setUp() {}
void tearDown() {}

static Frame parseHex(const char* h) {
  auto bytes = fixtures::hex(h);
  Frame f;
  TEST_ASSERT_EQUAL(static_cast<int>(ParseStatus::Ok), static_cast<int>(parseFrame(bytes.data(), bytes.size(), f)));
  return f;
}

void test_build_request_matches_capture() {
  const uint8_t expInfo[] = {0xAA, 0x21, 0x00, 0x21, 0x00};
  const uint8_t expHandshake[] = {0xAA, 0x00, 0x00, 0x00, 0x00};
  auto info = buildRequest(kCmdInfo);
  auto hs = buildRequest(kCmdHandshake);
  TEST_ASSERT_EQUAL(5, info.size());
  TEST_ASSERT_EQUAL_UINT8_ARRAY(expInfo, info.data(), 5);
  TEST_ASSERT_EQUAL_UINT8_ARRAY(expHandshake, hs.data(), 5);
}

void test_decode_info_1A2B() {
  Frame f = parseHex(fixtures::kInfo1A2B);
  TEST_ASSERT_EQUAL_HEX8(0x21, f.cmd);
  BatteryReading r;
  TEST_ASSERT_TRUE(decodeInfo(f.payload, r));
  TEST_ASSERT_FLOAT_WITHIN(0.0005f, 13.350f, r.voltage_v);
  TEST_ASSERT_FLOAT_WITHIN(0.0005f, 0.0f, r.current_a);
  TEST_ASSERT_EQUAL_UINT8(99, r.soc_pct);
  TEST_ASSERT_EQUAL_UINT8(100, r.soh_pct);
  TEST_ASSERT_FLOAT_WITHIN(0.005f, 19.89f, r.remaining_ah);
  TEST_ASSERT_FLOAT_WITHIN(0.005f, 20.00f, r.full_ah);
  TEST_ASSERT_EQUAL_UINT16(0, r.cycles);
  const int8_t temps[] = {21, 26, 26, 26, 22, 26};
  TEST_ASSERT_EQUAL_INT8_ARRAY(temps, r.temps_c.data(), 6);
}

void test_decode_info_3C4D() {
  Frame f = parseHex(fixtures::kInfo3C4D);
  BatteryReading r;
  TEST_ASSERT_TRUE(decodeInfo(f.payload, r));
  TEST_ASSERT_FLOAT_WITHIN(0.0005f, 13.460f, r.voltage_v);
  TEST_ASSERT_FLOAT_WITHIN(0.005f, 19.90f, r.remaining_ah);
}

void test_decode_cells_1A2B() {
  Frame f = parseHex(fixtures::kCells1A2B);
  BatteryReading r;
  TEST_ASSERT_TRUE(decodeCells(f.payload, r));
  TEST_ASSERT_EQUAL_UINT8(4, r.cell_count);
  const uint16_t cells[] = {3332, 3345, 3343, 3331};
  TEST_ASSERT_EQUAL_UINT16_ARRAY(cells, r.cells_mv.data(), 4);
  TEST_ASSERT_EQUAL_UINT16(3331, r.cellMinMv());
  TEST_ASSERT_EQUAL_UINT16(3345, r.cellMaxMv());
  TEST_ASSERT_EQUAL_UINT16(14, r.cellSpreadMv());
}

void test_decode_cells_with_count_prefix() {
  std::vector<uint8_t> p = {0x02, 0x04, 0x0d, 0x11, 0x0d};  // count 2: 3332, 3345
  BatteryReading r;
  TEST_ASSERT_TRUE(decodeCells(p, r));
  TEST_ASSERT_EQUAL_UINT8(2, r.cell_count);
  TEST_ASSERT_EQUAL_UINT16(3345, r.cells_mv[1]);
}

void test_negative_current_and_temperature() {
  std::vector<uint8_t> p(26, 0);
  p[0] = 0x90; p[1] = 0x33;                              // 13200 mV
  p[4] = 0x3C; p[5] = 0xF6; p[6] = 0xFF; p[7] = 0xFF;  // -2500 mA
  p[20] = 0xFB;                                          // -5 C
  BatteryReading r;
  TEST_ASSERT_TRUE(decodeInfo(p, r));
  TEST_ASSERT_FLOAT_WITHIN(0.0005f, -2.5f, r.current_a);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, -33.0f, r.power_w);
  TEST_ASSERT_EQUAL_INT8(-5, r.temps_c[0]);
}

void test_bad_checksum_rejected() {
  auto bytes = fixtures::hex(fixtures::kInfo1A2B);
  bytes[5] ^= 0x01;
  Frame f;
  TEST_ASSERT_EQUAL(static_cast<int>(ParseStatus::BadChecksum),
                    static_cast<int>(parseFrame(bytes.data(), bytes.size(), f)));
}

void test_short_frame_is_incomplete() {
  auto bytes = fixtures::hex(fixtures::kInfo1A2B);
  Frame f;
  TEST_ASSERT_EQUAL(static_cast<int>(ParseStatus::Incomplete), static_cast<int>(parseFrame(bytes.data(), 20, f)));
}

void test_bad_header_rejected() {
  const uint8_t junk[] = {0x55, 0x21, 0x00, 0x21, 0x00};
  Frame f;
  TEST_ASSERT_EQUAL(static_cast<int>(ParseStatus::BadHeader), static_cast<int>(parseFrame(junk, 5, f)));
}

void test_short_info_payload_rejected() {
  std::vector<uint8_t> p(10, 0);
  BatteryReading r;
  TEST_ASSERT_FALSE(decodeInfo(p, r));
}

void test_assembler_reassembles_20_byte_chunks() {
  auto bytes = fixtures::hex(fixtures::kCells3C4D);
  FrameAssembler a;
  for (size_t i = 0; i < bytes.size(); i += 20) {
    TEST_ASSERT_FALSE(a.complete());
    a.feed(bytes.data() + i, std::min<size_t>(20, bytes.size() - i));
  }
  TEST_ASSERT_TRUE(a.complete());
  Frame f;
  TEST_ASSERT_EQUAL(static_cast<int>(ParseStatus::Ok), static_cast<int>(a.result(f)));
  BatteryReading r;
  TEST_ASSERT_TRUE(decodeCells(f.payload, r));
  const uint16_t cells[] = {3374, 3373, 3368, 3347};
  TEST_ASSERT_EQUAL_UINT16_ARRAY(cells, r.cells_mv.data(), 4);
}

void test_assembler_ignores_noise_before_frame() {
  FrameAssembler a;
  const uint8_t noise[] = {0x01, 0x02};
  a.feed(noise, 2);
  TEST_ASSERT_EQUAL(0, a.size());
  auto bytes = fixtures::hex(fixtures::kInfo3C4D);
  a.feed(bytes.data(), bytes.size());
  TEST_ASSERT_TRUE(a.complete());
}

void test_looks_like_eco_worthy() {
  TEST_ASSERT_TRUE(looksLikeEcoWorthy("ECO1A2B", false));
  TEST_ASSERT_TRUE(looksLikeEcoWorthy("eco3c4d", false));
  TEST_ASSERT_TRUE(looksLikeEcoWorthy("DCH-1", false));
  TEST_ASSERT_TRUE(looksLikeEcoWorthy("", true));
  TEST_ASSERT_FALSE(looksLikeEcoWorthy("JBL Flip", false));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_build_request_matches_capture);
  RUN_TEST(test_decode_info_1A2B);
  RUN_TEST(test_decode_info_3C4D);
  RUN_TEST(test_decode_cells_1A2B);
  RUN_TEST(test_decode_cells_with_count_prefix);
  RUN_TEST(test_negative_current_and_temperature);
  RUN_TEST(test_bad_checksum_rejected);
  RUN_TEST(test_short_frame_is_incomplete);
  RUN_TEST(test_bad_header_rejected);
  RUN_TEST(test_short_info_payload_rejected);
  RUN_TEST(test_assembler_reassembles_20_byte_chunks);
  RUN_TEST(test_assembler_ignores_noise_before_frame);
  RUN_TEST(test_looks_like_eco_worthy);
  return UNITY_END();
}
```

- [ ] **Step 4: Run to see it fail**

Run: `pio test -e native -f test_protocol`
Expected: compile error, `core/EcoWorthyProtocol.h` not found.

- [ ] **Step 5: Write `src/core/BatteryReading.h`**

```cpp
#pragma once
#include <array>
#include <cstdint>

namespace bms {

constexpr int kMaxCells = 24;  // cell slots in a 0x22 reply
constexpr int kTempCount = 6;  // T1..T4, ambient, MOS

struct BatteryReading {
  float voltage_v = 0;
  float current_a = 0;  // assumed positive = charging; confirm under load
  float power_w = 0;
  uint8_t soc_pct = 0;
  uint8_t soh_pct = 0;
  float remaining_ah = 0;
  float full_ah = 0;
  uint16_t cycles = 0;
  std::array<int8_t, kTempCount> temps_c{};
  uint8_t cell_count = 0;
  std::array<uint16_t, kMaxCells> cells_mv{};

  uint16_t cellMinMv() const {
    uint16_t m = 0;
    for (int i = 0; i < cell_count; i++)
      if (m == 0 || cells_mv[i] < m) m = cells_mv[i];
    return m;
  }
  uint16_t cellMaxMv() const {
    uint16_t m = 0;
    for (int i = 0; i < cell_count; i++)
      if (cells_mv[i] > m) m = cells_mv[i];
    return m;
  }
  uint16_t cellSpreadMv() const { return cell_count ? cellMaxMv() - cellMinMv() : 0; }
  int8_t maxTempC() const {
    int8_t m = temps_c[0];
    for (int8_t t : temps_c)
      if (t > m) m = t;
    return m;
  }
};

}  // namespace bms
```

- [ ] **Step 6: Write `src/core/EcoWorthyProtocol.h`**

```cpp
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include "BatteryReading.h"

namespace bms::proto {

constexpr const char* kServiceUuid = "00000001-0000-1000-8000-00805f9b34fb";
constexpr const char* kWriteUuid = "00000002-0000-1000-8000-00805f9b34fb";
constexpr const char* kNotifyUuid = "00000003-0000-1000-8000-00805f9b34fb";

constexpr uint8_t kCmdHandshake = 0x00;
constexpr uint8_t kCmdInfo = 0x21;
constexpr uint8_t kCmdCells = 0x22;

std::vector<uint8_t> buildRequest(uint8_t cmd);

enum class ParseStatus { Ok, Incomplete, BadHeader, BadChecksum };

struct Frame {
  uint8_t cmd = 0;
  std::vector<uint8_t> payload;
};

ParseStatus parseFrame(const uint8_t* data, size_t len, Frame& out);

bool decodeInfo(const std::vector<uint8_t>& payload, BatteryReading& r);
bool decodeCells(const std::vector<uint8_t>& payload, BatteryReading& r);

bool looksLikeEcoWorthy(const std::string& name, bool advertisesService);

// Collects notification chunks until one whole frame is buffered.
class FrameAssembler {
 public:
  void reset() { buf_.clear(); }
  void feed(const uint8_t* data, size_t len);
  bool complete() const;
  ParseStatus result(Frame& out) const { return parseFrame(buf_.data(), buf_.size(), out); }
  size_t size() const { return buf_.size(); }

 private:
  std::vector<uint8_t> buf_;
};

}  // namespace bms::proto
```

- [ ] **Step 7: Write `src/core/EcoWorthyProtocol.cpp`**

```cpp
#include "EcoWorthyProtocol.h"
#include <cctype>

namespace bms::proto {
namespace {

uint16_t checksum(const uint8_t* data, size_t len) {
  uint32_t sum = 0;
  for (size_t i = 0; i < len; i++) sum += data[i];
  return static_cast<uint16_t>(sum & 0xFFFF);
}

int32_t readI32(const uint8_t* p) {
  return static_cast<int32_t>(static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
                              (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24));
}

uint16_t readU16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }

}  // namespace

std::vector<uint8_t> buildRequest(uint8_t cmd) {
  const uint8_t body[2] = {cmd, 0};
  const uint16_t cs = checksum(body, 2);
  return {0xAA, cmd, 0x00, static_cast<uint8_t>(cs & 0xFF), static_cast<uint8_t>(cs >> 8)};
}

ParseStatus parseFrame(const uint8_t* data, size_t len, Frame& out) {
  if (len < 1) return ParseStatus::Incomplete;
  if (data[0] != 0xAA) return ParseStatus::BadHeader;
  if (len < 3) return ParseStatus::Incomplete;
  const size_t n = data[2];
  if (len < n + 5) return ParseStatus::Incomplete;
  if (checksum(data + 1, n + 2) != readU16(data + 3 + n)) return ParseStatus::BadChecksum;
  out.cmd = data[1];
  out.payload.assign(data + 3, data + 3 + n);
  return ParseStatus::Ok;
}

bool decodeInfo(const std::vector<uint8_t>& p, BatteryReading& r) {
  if (p.size() < 26) return false;
  const uint8_t* d = p.data();
  r.voltage_v = readI32(d) / 1000.0f;
  r.current_a = readI32(d + 4) / 1000.0f;
  r.power_w = r.voltage_v * r.current_a;
  r.soc_pct = d[8];
  r.soh_pct = d[9];
  r.remaining_ah = readI32(d + 10) / 1000.0f;
  r.full_ah = readI32(d + 14) / 1000.0f;
  r.cycles = readU16(d + 18);
  for (int i = 0; i < kTempCount; i++) r.temps_c[i] = static_cast<int8_t>(d[20 + i]);
  return true;
}

bool decodeCells(const std::vector<uint8_t>& p, BatteryReading& r) {
  size_t start = 0;
  size_t count = p.size() / 2;
  if (p.size() % 2 == 1) {  // some firmware puts the cell count first
    start = 1;
    count = p[0];
    if (1 + count * 2 > p.size()) count = (p.size() - 1) / 2;
  }
  r.cell_count = 0;
  r.cells_mv.fill(0);
  for (size_t i = 0; i < count && r.cell_count < kMaxCells; i++) {
    const uint16_t mv = readU16(p.data() + start + i * 2);
    if (mv > 1000 && mv < 5000) r.cells_mv[r.cell_count++] = mv;
  }
  return r.cell_count > 0;
}

bool looksLikeEcoWorthy(const std::string& name, bool advertisesService) {
  if (advertisesService) return true;
  std::string up;
  for (char c : name) up += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  return up.rfind("ECO", 0) == 0 || up.rfind("DCH", 0) == 0 || up.rfind("BMS", 0) == 0;
}

void FrameAssembler::feed(const uint8_t* data, size_t len) {
  if (len == 0) return;
  if (buf_.empty() && data[0] != 0xAA) return;  // wait for a frame start
  buf_.insert(buf_.end(), data, data + len);
}

bool FrameAssembler::complete() const {
  return buf_.size() >= 3 && buf_.size() >= static_cast<size_t>(buf_[2]) + 5;
}

}  // namespace bms::proto
```

- [ ] **Step 8: Run the tests**

Run: `pio test -e native -f test_protocol`
Expected: `13 test cases: 13 succeeded`.

- [ ] **Step 9: Check the ESP32 build still resolves** — create a placeholder `src/main.cpp` so the core2 env links:

```cpp
#include <Arduino.h>
void setup() {}
void loop() { delay(1000); }
```

Run: `pio run -e core2`
Expected: `SUCCESS`.

- [ ] **Step 10: Commit**

```bash
git add platformio.ini src test
git commit -m "Add Eco-Worthy protocol decoder with tests from captured frames

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

---

### Task 2: INI reader and writer

**Files:**
- Create: `src/core/Ini.h`, `src/core/Ini.cpp`
- Test: `test/test_ini/test_main.cpp`

**Interfaces:**
- Produces: `class bms::Ini { static Ini parse(const std::string&); std::string serialize() const; bool has(section,key) const; std::string get(section,key,def="") const; void set(section,key,value); void removeKey(section,key); void removeSection(section); bool hasSection(section) const; }`. Lookups ignore case. Keys before the first section live in section `""`.

- [ ] **Step 1: Write the failing tests** — `test/test_ini/test_main.cpp`

```cpp
#include <unity.h>
#include "core/Ini.h"

using bms::Ini;

void setUp() {}
void tearDown() {}

void test_parses_sections_and_keys() {
  Ini ini = Ini::parse("[general]\ninterval_min = 5\n\n[mqtt]\nhost=192.168.1.10\n");
  TEST_ASSERT_EQUAL_STRING("5", ini.get("general", "interval_min").c_str());
  TEST_ASSERT_EQUAL_STRING("192.168.1.10", ini.get("mqtt", "host").c_str());
}

void test_missing_key_returns_default() {
  Ini ini = Ini::parse("[general]\n");
  TEST_ASSERT_EQUAL_STRING("x", ini.get("general", "nope", "x").c_str());
  TEST_ASSERT_EQUAL_STRING("", ini.get("other", "nope").c_str());
  TEST_ASSERT_FALSE(ini.has("general", "nope"));
  TEST_ASSERT_TRUE(ini.hasSection("general"));
}

void test_skips_comments_and_strips_inline_comments() {
  Ini ini = Ini::parse("; top\n# hash\n[general]\ntimezone = PST8PDT,M3.2.0,M11.1.0   ; POSIX TZ\n");
  TEST_ASSERT_EQUAL_STRING("PST8PDT,M3.2.0,M11.1.0", ini.get("general", "timezone").c_str());
}

void test_semicolon_inside_value_without_space_is_kept() {
  Ini ini = Ini::parse("[wifi]\npass1 = ab;cd#ef\n");
  TEST_ASSERT_EQUAL_STRING("ab;cd#ef", ini.get("wifi", "pass1").c_str());
}

void test_quoted_values_keep_spaces_and_semicolons() {
  Ini ini = Ini::parse("[wifi]\npass1 = \" a ; b \"\n");
  TEST_ASSERT_EQUAL_STRING(" a ; b ", ini.get("wifi", "pass1").c_str());
}

void test_value_may_contain_equals() {
  Ini ini = Ini::parse("[wifi]\npass1 = a=b=c\n");
  TEST_ASSERT_EQUAL_STRING("a=b=c", ini.get("wifi", "pass1").c_str());
}

void test_lookup_ignores_case() {
  Ini ini = Ini::parse("[General]\nInterval_Min = 7\n");
  TEST_ASSERT_EQUAL_STRING("7", ini.get("general", "interval_min").c_str());
}

void test_set_updates_and_appends() {
  Ini ini = Ini::parse("[general]\na = 1\n");
  ini.set("general", "a", "2");
  ini.set("general", "b", "3");
  ini.set("new", "c", "4");
  TEST_ASSERT_EQUAL_STRING("2", ini.get("general", "a").c_str());
  TEST_ASSERT_EQUAL_STRING("3", ini.get("general", "b").c_str());
  TEST_ASSERT_EQUAL_STRING("4", ini.get("new", "c").c_str());
}

void test_remove_key_and_section() {
  Ini ini = Ini::parse("[a]\nx = 1\ny = 2\n[b]\nz = 3\n");
  ini.removeKey("a", "x");
  ini.removeSection("b");
  TEST_ASSERT_FALSE(ini.has("a", "x"));
  TEST_ASSERT_TRUE(ini.has("a", "y"));
  TEST_ASSERT_FALSE(ini.hasSection("b"));
}

void test_round_trip_keeps_unknown_keys() {
  Ini ini = Ini::parse("[general]\ninterval_min = 5\ncustom = keep me\n[extra]\nfoo = bar\n");
  ini.set("general", "interval_min", "10");
  Ini again = Ini::parse(ini.serialize());
  TEST_ASSERT_EQUAL_STRING("10", again.get("general", "interval_min").c_str());
  TEST_ASSERT_EQUAL_STRING("keep me", again.get("general", "custom").c_str());
  TEST_ASSERT_EQUAL_STRING("bar", again.get("extra", "foo").c_str());
}

void test_serialize_quotes_values_that_need_it() {
  Ini ini;
  ini.set("wifi", "pass1", " x ; y");
  Ini again = Ini::parse(ini.serialize());
  TEST_ASSERT_EQUAL_STRING(" x ; y", again.get("wifi", "pass1").c_str());
}

void test_serialize_layout() {
  Ini ini;
  ini.set("general", "interval_min", "5");
  ini.set("mqtt", "host", "");
  const std::string expected =
      "; BMS Monitor settings. The device rewrites this file and does not keep comments.\n"
      "\n[general]\ninterval_min = 5\n"
      "\n[mqtt]\nhost = \n";
  TEST_ASSERT_EQUAL_STRING(expected.c_str(), ini.serialize().c_str());
}

void test_keys_before_first_section() {
  Ini ini = Ini::parse("top = 1\n[a]\nx = 2\n");
  TEST_ASSERT_EQUAL_STRING("1", ini.get("", "top").c_str());
  Ini again = Ini::parse(ini.serialize());
  TEST_ASSERT_EQUAL_STRING("1", again.get("", "top").c_str());
  TEST_ASSERT_EQUAL_STRING("2", again.get("a", "x").c_str());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_parses_sections_and_keys);
  RUN_TEST(test_missing_key_returns_default);
  RUN_TEST(test_skips_comments_and_strips_inline_comments);
  RUN_TEST(test_semicolon_inside_value_without_space_is_kept);
  RUN_TEST(test_quoted_values_keep_spaces_and_semicolons);
  RUN_TEST(test_value_may_contain_equals);
  RUN_TEST(test_lookup_ignores_case);
  RUN_TEST(test_set_updates_and_appends);
  RUN_TEST(test_remove_key_and_section);
  RUN_TEST(test_round_trip_keeps_unknown_keys);
  RUN_TEST(test_serialize_quotes_values_that_need_it);
  RUN_TEST(test_serialize_layout);
  RUN_TEST(test_keys_before_first_section);
  return UNITY_END();
}
```

- [ ] **Step 2: Run to see it fail**

Run: `pio test -e native -f test_ini`
Expected: compile error, `core/Ini.h` not found.

- [ ] **Step 3: Write `src/core/Ini.h`**

```cpp
#pragma once
#include <string>
#include <utility>
#include <vector>

namespace bms {

// Minimal INI document. Keeps section and key order; drops comments.
class Ini {
 public:
  static Ini parse(const std::string& text);
  std::string serialize() const;

  bool has(const std::string& section, const std::string& key) const;
  std::string get(const std::string& section, const std::string& key, const std::string& def = "") const;
  void set(const std::string& section, const std::string& key, const std::string& value);
  void removeKey(const std::string& section, const std::string& key);
  void removeSection(const std::string& section);
  bool hasSection(const std::string& section) const;

 private:
  struct Section {
    std::string name;
    std::vector<std::pair<std::string, std::string>> entries;
  };
  std::vector<Section> sections_;
  Section* find(const std::string& name);
  const Section* find(const std::string& name) const;
};

}  // namespace bms
```

- [ ] **Step 4: Write `src/core/Ini.cpp`**

```cpp
#include "Ini.h"
#include <cctype>
#include <sstream>

namespace bms {
namespace {

std::string trim(const std::string& s) {
  size_t b = 0, e = s.size();
  while (b < e && std::isspace(static_cast<unsigned char>(s[b]))) b++;
  while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) e--;
  return s.substr(b, e - b);
}

bool iequals(const std::string& a, const std::string& b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); i++)
    if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
  return true;
}

// "value", "  value ; comment", or "\"quoted ; value\"".
std::string parseValue(const std::string& raw) {
  const std::string v = trim(raw);
  if (v.size() >= 2 && v.front() == '"') {
    const size_t close = v.find('"', 1);
    if (close != std::string::npos) return v.substr(1, close - 1);
  }
  for (size_t i = 1; i < v.size(); i++)
    if (v[i] == ';' && std::isspace(static_cast<unsigned char>(v[i - 1]))) return trim(v.substr(0, i));
  return v;
}

std::string formatValue(const std::string& v) {
  if (v.empty()) return v;
  const bool quote = std::isspace(static_cast<unsigned char>(v.front())) ||
                     std::isspace(static_cast<unsigned char>(v.back())) || v.front() == '"' ||
                     v.find(';') != std::string::npos || v.find('#') != std::string::npos;
  return quote ? "\"" + v + "\"" : v;
}

}  // namespace

Ini Ini::parse(const std::string& text) {
  Ini ini;
  std::istringstream in(text);
  std::string line;
  std::string section;
  while (std::getline(in, line)) {
    const std::string t = trim(line);
    if (t.empty() || t[0] == ';' || t[0] == '#') continue;
    if (t.front() == '[') {
      const size_t close = t.find(']');
      section = trim(t.substr(1, close == std::string::npos ? std::string::npos : close - 1));
      if (!ini.find(section)) ini.sections_.push_back({section, {}});
      continue;
    }
    const size_t eq = t.find('=');
    if (eq == std::string::npos) continue;
    const std::string key = trim(t.substr(0, eq));
    if (!key.empty()) ini.set(section, key, parseValue(t.substr(eq + 1)));
  }
  return ini;
}

std::string Ini::serialize() const {
  std::string out = "; BMS Monitor settings. The device rewrites this file and does not keep comments.\n";
  if (const Section* global = find("")) {
    out += "\n";
    for (const auto& kv : global->entries) out += kv.first + " = " + formatValue(kv.second) + "\n";
  }
  for (const auto& s : sections_) {
    if (s.name.empty()) continue;
    out += "\n[" + s.name + "]\n";
    for (const auto& kv : s.entries) out += kv.first + " = " + formatValue(kv.second) + "\n";
  }
  return out;
}

Ini::Section* Ini::find(const std::string& name) {
  for (auto& s : sections_)
    if (iequals(s.name, name)) return &s;
  return nullptr;
}

const Ini::Section* Ini::find(const std::string& name) const {
  for (const auto& s : sections_)
    if (iequals(s.name, name)) return &s;
  return nullptr;
}

bool Ini::hasSection(const std::string& section) const { return find(section) != nullptr; }

bool Ini::has(const std::string& section, const std::string& key) const {
  const Section* s = find(section);
  if (!s) return false;
  for (const auto& kv : s->entries)
    if (iequals(kv.first, key)) return true;
  return false;
}

std::string Ini::get(const std::string& section, const std::string& key, const std::string& def) const {
  const Section* s = find(section);
  if (!s) return def;
  for (const auto& kv : s->entries)
    if (iequals(kv.first, key)) return kv.second;
  return def;
}

void Ini::set(const std::string& section, const std::string& key, const std::string& value) {
  Section* s = find(section);
  if (!s) {
    sections_.push_back({section, {}});
    s = &sections_.back();
  }
  for (auto& kv : s->entries)
    if (iequals(kv.first, key)) {
      kv.second = value;
      return;
    }
  s->entries.emplace_back(key, value);
}

void Ini::removeKey(const std::string& section, const std::string& key) {
  Section* s = find(section);
  if (!s) return;
  for (auto it = s->entries.begin(); it != s->entries.end(); ++it)
    if (iequals(it->first, key)) {
      s->entries.erase(it);
      return;
    }
}

void Ini::removeSection(const std::string& section) {
  for (auto it = sections_.begin(); it != sections_.end(); ++it)
    if (iequals(it->name, section)) {
      sections_.erase(it);
      return;
    }
}

}  // namespace bms
```

- [ ] **Step 5: Run the tests**

Run: `pio test -e native -f test_ini`
Expected: `13 test cases: 13 succeeded`.

- [ ] **Step 6: Commit**

```bash
git add src/core/Ini.h src/core/Ini.cpp test/test_ini
git commit -m "Add INI reader/writer that keeps unknown keys

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

---

### Task 3: Settings model

**Files:**
- Create: `src/core/Settings.h`, `src/core/Settings.cpp`
- Test: `test/test_settings/test_main.cpp`

**Interfaces:**
- Consumes: `bms::Ini` (Task 2).
- Produces: `kMaxBatteries=4`, `kMaxWifi=8`; structs `BatteryEntry{name, mac, addr_type}`, `WifiEntry{ssid, pass}`, `AlertLimits{soc_low_pct, cell_low_v, cell_high_v, cell_spread_mv, temp_high_c, missed_polls}`, `MqttSettings{enabled, host, port, user, pass, on_battery}`, `DisplaySettings{brightness_pct, dim_after_s, off_after_s}`, `enum class WifiAddResult{Added, Updated, Full}`; `struct Settings{interval_min, timezone, mute, display, alerts, batteries, wifi, mqtt; static Settings fromIni(const Ini&); void toIni(Ini&) const; int findBattery(mac) const; bool addBattery(const BatteryEntry&); bool removeBattery(mac); WifiAddResult addOrUpdateWifi(ssid, pass); bool replaceWifi(size_t, ssid, pass);}`; `std::string normalizeMac(const std::string&)`; `std::vector<int> rankKnownNetworks(const std::vector<WifiEntry>&, const std::vector<std::pair<std::string,int>>& visible)`.

- [ ] **Step 1: Write the failing tests** — `test/test_settings/test_main.cpp`

```cpp
#include <unity.h>
#include "core/Settings.h"

using namespace bms;

void setUp() {}
void tearDown() {}

static const char* kExample = R"(
[general]
interval_min = 10
timezone = EET-2EEST,M3.5.0/3,M10.5.0/4
mute = true

[display]
brightness = 80
dim_after_s = 60
off_after_s = 0

[alerts]
soc_low_pct = 15
cell_low_v = 2.90
cell_high_v = 3.60
cell_spread_mv = 80
temp_high_c = 45
missed_polls = 3

[battery1]
name = House
mac = C0:FF:EE:01:1A:2B
addr_type = 1

[battery2]
mac = c0:ff:ee:00:3c:4d

[wifi]
ssid1 = Home
pass1 = secret
ssid2 = Van
pass2 =

[mqtt]
enabled = yes
host = 192.168.1.10
port = 1884
user = ha
pass = pw
on_battery = 1
)";

void test_defaults_when_empty() {
  Settings s = Settings::fromIni(Ini());
  TEST_ASSERT_EQUAL(5, s.interval_min);
  TEST_ASSERT_EQUAL_STRING("PST8PDT,M3.2.0,M11.1.0", s.timezone.c_str());
  TEST_ASSERT_FALSE(s.mute);
  TEST_ASSERT_EQUAL(60, s.display.brightness_pct);
  TEST_ASSERT_EQUAL(120, s.display.dim_after_s);
  TEST_ASSERT_EQUAL(600, s.display.off_after_s);
  TEST_ASSERT_EQUAL(20, s.alerts.soc_low_pct);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 3.00f, s.alerts.cell_low_v);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 3.65f, s.alerts.cell_high_v);
  TEST_ASSERT_EQUAL(100, s.alerts.cell_spread_mv);
  TEST_ASSERT_EQUAL(50, s.alerts.temp_high_c);
  TEST_ASSERT_EQUAL(2, s.alerts.missed_polls);
  TEST_ASSERT_EQUAL(0, s.batteries.size());
  TEST_ASSERT_EQUAL(0, s.wifi.size());
  TEST_ASSERT_FALSE(s.mqtt.enabled);
  TEST_ASSERT_EQUAL(1883, s.mqtt.port);
  TEST_ASSERT_FALSE(s.mqtt.on_battery);
}

void test_reads_every_field() {
  Settings s = Settings::fromIni(Ini::parse(kExample));
  TEST_ASSERT_EQUAL(10, s.interval_min);
  TEST_ASSERT_EQUAL_STRING("EET-2EEST,M3.5.0/3,M10.5.0/4", s.timezone.c_str());
  TEST_ASSERT_TRUE(s.mute);
  TEST_ASSERT_EQUAL(80, s.display.brightness_pct);
  TEST_ASSERT_EQUAL(60, s.display.dim_after_s);
  TEST_ASSERT_EQUAL(0, s.display.off_after_s);
  TEST_ASSERT_EQUAL(15, s.alerts.soc_low_pct);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 2.90f, s.alerts.cell_low_v);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 3.60f, s.alerts.cell_high_v);
  TEST_ASSERT_EQUAL(80, s.alerts.cell_spread_mv);
  TEST_ASSERT_EQUAL(45, s.alerts.temp_high_c);
  TEST_ASSERT_EQUAL(3, s.alerts.missed_polls);
  TEST_ASSERT_EQUAL(2, s.batteries.size());
  TEST_ASSERT_EQUAL_STRING("House", s.batteries[0].name.c_str());
  TEST_ASSERT_EQUAL_STRING("c0:ff:ee:01:1a:2b", s.batteries[0].mac.c_str());
  TEST_ASSERT_EQUAL_UINT8(1, s.batteries[0].addr_type);
  TEST_ASSERT_EQUAL_STRING("c0:ff:ee:00:3c:4d", s.batteries[1].name.c_str());  // name defaults to the MAC
  TEST_ASSERT_EQUAL(2, s.wifi.size());
  TEST_ASSERT_EQUAL_STRING("Van", s.wifi[1].ssid.c_str());
  TEST_ASSERT_EQUAL_STRING("", s.wifi[1].pass.c_str());
  TEST_ASSERT_TRUE(s.mqtt.enabled);
  TEST_ASSERT_EQUAL_STRING("192.168.1.10", s.mqtt.host.c_str());
  TEST_ASSERT_EQUAL(1884, s.mqtt.port);
  TEST_ASSERT_EQUAL_STRING("ha", s.mqtt.user.c_str());
  TEST_ASSERT_EQUAL_STRING("pw", s.mqtt.pass.c_str());
  TEST_ASSERT_TRUE(s.mqtt.on_battery);
}

void test_clamps_and_falls_back() {
  Settings s = Settings::fromIni(Ini::parse("[general]\ninterval_min = 0\n[display]\nbrightness = abc\n[mqtt]\nport = 70000\n"));
  TEST_ASSERT_EQUAL(1, s.interval_min);
  TEST_ASSERT_EQUAL(60, s.display.brightness_pct);
  TEST_ASSERT_EQUAL(65535, s.mqtt.port);
  s = Settings::fromIni(Ini::parse("[general]\ninterval_min = 500\n"));
  TEST_ASSERT_EQUAL(60, s.interval_min);
}

void test_ignores_duplicate_batteries_and_fifth_slot() {
  Settings s = Settings::fromIni(Ini::parse(
      "[battery1]\nmac = aa:aa:aa:aa:aa:01\n[battery2]\nmac = AA:AA:AA:AA:AA:01\n"
      "[battery3]\nmac = aa:aa:aa:aa:aa:03\n[battery5]\nmac = aa:aa:aa:aa:aa:05\n"));
  TEST_ASSERT_EQUAL(2, s.batteries.size());
}

void test_round_trip_through_ini() {
  Settings s = Settings::fromIni(Ini::parse(kExample));
  Ini ini;
  s.toIni(ini);
  Settings again = Settings::fromIni(Ini::parse(ini.serialize()));
  TEST_ASSERT_EQUAL(s.interval_min, again.interval_min);
  TEST_ASSERT_EQUAL_STRING(s.timezone.c_str(), again.timezone.c_str());
  TEST_ASSERT_EQUAL(2, again.batteries.size());
  TEST_ASSERT_EQUAL_STRING("House", again.batteries[0].name.c_str());
  TEST_ASSERT_EQUAL_UINT8(1, again.batteries[0].addr_type);
  TEST_ASSERT_EQUAL(2, again.wifi.size());
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 2.90f, again.alerts.cell_low_v);
  TEST_ASSERT_TRUE(again.mqtt.on_battery);
  TEST_ASSERT_EQUAL_STRING("pw", again.mqtt.pass.c_str());
}

void test_to_ini_keeps_unknown_keys_and_drops_removed_battery() {
  Ini ini = Ini::parse(std::string(kExample) + "\n[custom]\nnote = hello\n");
  Settings s = Settings::fromIni(ini);
  TEST_ASSERT_TRUE(s.removeBattery("C0:FF:EE:01:1A:2B"));
  s.toIni(ini);
  TEST_ASSERT_EQUAL_STRING("hello", ini.get("custom", "note").c_str());
  TEST_ASSERT_EQUAL_STRING("c0:ff:ee:00:3c:4d", ini.get("battery1", "mac").c_str());
  TEST_ASSERT_FALSE(ini.hasSection("battery2"));
}

void test_empty_wifi_list_writes_a_template() {
  Ini ini;
  Settings().toIni(ini);
  TEST_ASSERT_TRUE(ini.has("wifi", "ssid1"));
  TEST_ASSERT_EQUAL(0, Settings::fromIni(ini).wifi.size());
}

void test_add_battery_rules() {
  Settings s;
  for (int i = 0; i < kMaxBatteries; i++)
    TEST_ASSERT_TRUE(s.addBattery({"B" + std::to_string(i), "aa:aa:aa:aa:aa:0" + std::to_string(i), 0}));
  TEST_ASSERT_FALSE(s.addBattery({"B5", "aa:aa:aa:aa:aa:05", 0}));  // full
  Settings t;
  TEST_ASSERT_TRUE(t.addBattery({"X", "AA:BB:CC:DD:EE:FF", 0}));
  TEST_ASSERT_FALSE(t.addBattery({"Y", "aa:bb:cc:dd:ee:ff", 0}));  // already saved
  TEST_ASSERT_EQUAL(0, t.findBattery("aa:bb:cc:dd:ee:ff"));
  TEST_ASSERT_EQUAL_STRING("aa:bb:cc:dd:ee:ff", t.batteries[0].mac.c_str());
}

void test_wifi_add_update_full_replace() {
  Settings s;
  TEST_ASSERT_EQUAL(static_cast<int>(WifiAddResult::Added), static_cast<int>(s.addOrUpdateWifi("Home", "a")));
  TEST_ASSERT_EQUAL(static_cast<int>(WifiAddResult::Updated), static_cast<int>(s.addOrUpdateWifi("Home", "b")));
  TEST_ASSERT_EQUAL_STRING("b", s.wifi[0].pass.c_str());
  for (int i = 1; i < kMaxWifi; i++) s.addOrUpdateWifi("Net" + std::to_string(i), "p");
  TEST_ASSERT_EQUAL(kMaxWifi, s.wifi.size());
  TEST_ASSERT_EQUAL(static_cast<int>(WifiAddResult::Full), static_cast<int>(s.addOrUpdateWifi("Cafe", "c")));
  TEST_ASSERT_TRUE(s.replaceWifi(3, "Cafe", "c"));
  TEST_ASSERT_EQUAL_STRING("Cafe", s.wifi[3].ssid.c_str());
  TEST_ASSERT_FALSE(s.replaceWifi(99, "X", "y"));
}

void test_rank_known_networks() {
  std::vector<WifiEntry> known = {{"Home", "a"}, {"Van", "b"}, {"Hidden", "c"}};
  std::vector<std::pair<std::string, int>> visible = {{"Van", -80}, {"Home", -50}, {"Cafe", -40}, {"Home", -70}};
  std::vector<int> order = rankKnownNetworks(known, visible);
  TEST_ASSERT_EQUAL(3, order.size());
  TEST_ASSERT_EQUAL(0, order[0]);  // Home: strongest known
  TEST_ASSERT_EQUAL(1, order[1]);  // Van
  TEST_ASSERT_EQUAL(2, order[2]);  // Hidden: not seen, tried last
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_defaults_when_empty);
  RUN_TEST(test_reads_every_field);
  RUN_TEST(test_clamps_and_falls_back);
  RUN_TEST(test_ignores_duplicate_batteries_and_fifth_slot);
  RUN_TEST(test_round_trip_through_ini);
  RUN_TEST(test_to_ini_keeps_unknown_keys_and_drops_removed_battery);
  RUN_TEST(test_empty_wifi_list_writes_a_template);
  RUN_TEST(test_add_battery_rules);
  RUN_TEST(test_wifi_add_update_full_replace);
  RUN_TEST(test_rank_known_networks);
  return UNITY_END();
}
```

- [ ] **Step 2: Run to see it fail**

Run: `pio test -e native -f test_settings`
Expected: compile error, `core/Settings.h` not found.

- [ ] **Step 3: Write `src/core/Settings.h`**

```cpp
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>
#include "Ini.h"

namespace bms {

constexpr int kMaxBatteries = 4;
constexpr int kMaxWifi = 8;

struct BatteryEntry {
  std::string name;
  std::string mac;  // lower case, "aa:bb:cc:dd:ee:ff"
  uint8_t addr_type = 0;  // 0 public, 1 random
};

struct WifiEntry {
  std::string ssid;
  std::string pass;
};

struct AlertLimits {
  int soc_low_pct = 20;
  float cell_low_v = 3.00f;
  float cell_high_v = 3.65f;
  int cell_spread_mv = 100;
  int temp_high_c = 50;
  int missed_polls = 2;
};

struct MqttSettings {
  bool enabled = false;
  std::string host;
  uint16_t port = 1883;
  std::string user;
  std::string pass;
  bool on_battery = false;
};

struct DisplaySettings {
  int brightness_pct = 60;
  int dim_after_s = 120;  // 0 = never
  int off_after_s = 600;  // 0 = never
};

enum class WifiAddResult { Added, Updated, Full };

struct Settings {
  int interval_min = 5;
  std::string timezone = "PST8PDT,M3.2.0,M11.1.0";
  bool mute = false;
  DisplaySettings display;
  AlertLimits alerts;
  std::vector<BatteryEntry> batteries;
  std::vector<WifiEntry> wifi;
  MqttSettings mqtt;

  static Settings fromIni(const Ini& ini);
  void toIni(Ini& ini) const;  // updates known keys, keeps the rest

  int findBattery(const std::string& mac) const;
  bool addBattery(const BatteryEntry& b);  // false when full or already saved
  bool removeBattery(const std::string& mac);

  WifiAddResult addOrUpdateWifi(const std::string& ssid, const std::string& pass);
  bool replaceWifi(size_t index, const std::string& ssid, const std::string& pass);
};

std::string normalizeMac(const std::string& mac);

// Indexes into `known`: networks seen now, strongest first, then the ones not seen
// (they may be hidden SSIDs).
std::vector<int> rankKnownNetworks(const std::vector<WifiEntry>& known,
                                   const std::vector<std::pair<std::string, int>>& visible);

}  // namespace bms
```

- [ ] **Step 4: Write `src/core/Settings.cpp`**

```cpp
#include "Settings.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>

namespace bms {
namespace {

int toInt(const std::string& s, int def) {
  if (s.empty()) return def;
  char* end = nullptr;
  const long v = std::strtol(s.c_str(), &end, 10);
  return (end && *end == '\0') ? static_cast<int>(v) : def;
}

float toFloat(const std::string& s, float def) {
  if (s.empty()) return def;
  char* end = nullptr;
  const float v = std::strtof(s.c_str(), &end);
  return (end && *end == '\0') ? v : def;
}

bool toBool(const std::string& s, bool def) {
  std::string l;
  for (char c : s) l += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  if (l == "true" || l == "1" || l == "yes" || l == "on") return true;
  if (l == "false" || l == "0" || l == "no" || l == "off") return false;
  return def;
}

int clampi(int v, int lo, int hi) { return std::max(lo, std::min(hi, v)); }
float clampf(float v, float lo, float hi) { return std::max(lo, std::min(hi, v)); }

std::string fmt2(float v) {
  char b[16];
  std::snprintf(b, sizeof b, "%.2f", v);
  return b;
}

const char* boolStr(bool b) { return b ? "true" : "false"; }

}  // namespace

std::string normalizeMac(const std::string& mac) {
  std::string out;
  for (char c : mac) out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return out;
}

Settings Settings::fromIni(const Ini& ini) {
  Settings s;
  s.interval_min = clampi(toInt(ini.get("general", "interval_min"), s.interval_min), 1, 60);
  const std::string tz = ini.get("general", "timezone");
  if (!tz.empty()) s.timezone = tz;
  s.mute = toBool(ini.get("general", "mute"), s.mute);

  DisplaySettings& d = s.display;
  d.brightness_pct = clampi(toInt(ini.get("display", "brightness"), d.brightness_pct), 5, 100);
  d.dim_after_s = clampi(toInt(ini.get("display", "dim_after_s"), d.dim_after_s), 0, 86400);
  d.off_after_s = clampi(toInt(ini.get("display", "off_after_s"), d.off_after_s), 0, 86400);

  AlertLimits& a = s.alerts;
  a.soc_low_pct = clampi(toInt(ini.get("alerts", "soc_low_pct"), a.soc_low_pct), 0, 100);
  a.cell_low_v = clampf(toFloat(ini.get("alerts", "cell_low_v"), a.cell_low_v), 2.0f, 4.5f);
  a.cell_high_v = clampf(toFloat(ini.get("alerts", "cell_high_v"), a.cell_high_v), 2.0f, 4.5f);
  a.cell_spread_mv = clampi(toInt(ini.get("alerts", "cell_spread_mv"), a.cell_spread_mv), 5, 1000);
  a.temp_high_c = clampi(toInt(ini.get("alerts", "temp_high_c"), a.temp_high_c), 0, 100);
  a.missed_polls = clampi(toInt(ini.get("alerts", "missed_polls"), a.missed_polls), 1, 20);

  for (int i = 1; i <= kMaxBatteries; i++) {
    const std::string sec = "battery" + std::to_string(i);
    const std::string mac = normalizeMac(ini.get(sec, "mac"));
    if (mac.empty() || s.findBattery(mac) >= 0) continue;
    BatteryEntry b;
    b.mac = mac;
    b.name = ini.get(sec, "name", mac);
    b.addr_type = static_cast<uint8_t>(clampi(toInt(ini.get(sec, "addr_type"), 0), 0, 1));
    s.batteries.push_back(b);
  }

  for (int i = 1; i <= kMaxWifi; i++) {
    const std::string n = std::to_string(i);
    const std::string ssid = ini.get("wifi", "ssid" + n);
    if (!ssid.empty()) s.wifi.push_back({ssid, ini.get("wifi", "pass" + n)});
  }

  MqttSettings& m = s.mqtt;
  m.enabled = toBool(ini.get("mqtt", "enabled"), m.enabled);
  m.host = ini.get("mqtt", "host");
  m.port = static_cast<uint16_t>(clampi(toInt(ini.get("mqtt", "port"), m.port), 1, 65535));
  m.user = ini.get("mqtt", "user");
  m.pass = ini.get("mqtt", "pass");
  m.on_battery = toBool(ini.get("mqtt", "on_battery"), m.on_battery);
  return s;
}

void Settings::toIni(Ini& ini) const {
  ini.set("general", "interval_min", std::to_string(interval_min));
  ini.set("general", "timezone", timezone);
  ini.set("general", "mute", boolStr(mute));

  ini.set("display", "brightness", std::to_string(display.brightness_pct));
  ini.set("display", "dim_after_s", std::to_string(display.dim_after_s));
  ini.set("display", "off_after_s", std::to_string(display.off_after_s));

  ini.set("alerts", "soc_low_pct", std::to_string(alerts.soc_low_pct));
  ini.set("alerts", "cell_low_v", fmt2(alerts.cell_low_v));
  ini.set("alerts", "cell_high_v", fmt2(alerts.cell_high_v));
  ini.set("alerts", "cell_spread_mv", std::to_string(alerts.cell_spread_mv));
  ini.set("alerts", "temp_high_c", std::to_string(alerts.temp_high_c));
  ini.set("alerts", "missed_polls", std::to_string(alerts.missed_polls));

  for (int i = 1; i <= kMaxWifi; i++) {
    ini.removeKey("wifi", "ssid" + std::to_string(i));
    ini.removeKey("wifi", "pass" + std::to_string(i));
  }
  if (wifi.empty()) {
    ini.set("wifi", "ssid1", "");
    ini.set("wifi", "pass1", "");
  }
  for (size_t i = 0; i < wifi.size(); i++) {
    ini.set("wifi", "ssid" + std::to_string(i + 1), wifi[i].ssid);
    ini.set("wifi", "pass" + std::to_string(i + 1), wifi[i].pass);
  }

  ini.set("mqtt", "enabled", boolStr(mqtt.enabled));
  ini.set("mqtt", "host", mqtt.host);
  ini.set("mqtt", "port", std::to_string(mqtt.port));
  ini.set("mqtt", "user", mqtt.user);
  ini.set("mqtt", "pass", mqtt.pass);
  ini.set("mqtt", "on_battery", boolStr(mqtt.on_battery));

  for (int i = 1; i <= kMaxBatteries; i++) ini.removeSection("battery" + std::to_string(i));
  for (size_t i = 0; i < batteries.size(); i++) {
    const std::string sec = "battery" + std::to_string(i + 1);
    ini.set(sec, "name", batteries[i].name);
    ini.set(sec, "mac", batteries[i].mac);
    ini.set(sec, "addr_type", std::to_string(batteries[i].addr_type));
  }
}

int Settings::findBattery(const std::string& mac) const {
  const std::string m = normalizeMac(mac);
  for (size_t i = 0; i < batteries.size(); i++)
    if (batteries[i].mac == m) return static_cast<int>(i);
  return -1;
}

bool Settings::addBattery(const BatteryEntry& b) {
  if (static_cast<int>(batteries.size()) >= kMaxBatteries || findBattery(b.mac) >= 0) return false;
  BatteryEntry copy = b;
  copy.mac = normalizeMac(b.mac);
  batteries.push_back(copy);
  return true;
}

bool Settings::removeBattery(const std::string& mac) {
  const int i = findBattery(mac);
  if (i < 0) return false;
  batteries.erase(batteries.begin() + i);
  return true;
}

WifiAddResult Settings::addOrUpdateWifi(const std::string& ssid, const std::string& pass) {
  for (auto& w : wifi)
    if (w.ssid == ssid) {
      w.pass = pass;
      return WifiAddResult::Updated;
    }
  if (static_cast<int>(wifi.size()) >= kMaxWifi) return WifiAddResult::Full;
  wifi.push_back({ssid, pass});
  return WifiAddResult::Added;
}

bool Settings::replaceWifi(size_t index, const std::string& ssid, const std::string& pass) {
  if (index >= wifi.size()) return false;
  wifi[index] = {ssid, pass};
  return true;
}

std::vector<int> rankKnownNetworks(const std::vector<WifiEntry>& known,
                                   const std::vector<std::pair<std::string, int>>& visible) {
  std::vector<std::pair<std::string, int>> sorted = visible;
  std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
  std::vector<int> order;
  auto add = [&order](int i) {
    if (std::find(order.begin(), order.end(), i) == order.end()) order.push_back(i);
  };
  for (const auto& v : sorted)
    for (size_t i = 0; i < known.size(); i++)
      if (known[i].ssid == v.first) add(static_cast<int>(i));
  for (size_t i = 0; i < known.size(); i++) add(static_cast<int>(i));
  return order;
}

}  // namespace bms
```

- [ ] **Step 5: Run the tests**

Run: `pio test -e native -f test_settings`
Expected: `10 test cases: 10 succeeded`.

- [ ] **Step 6: Commit**

```bash
git add src/core/Settings.h src/core/Settings.cpp test/test_settings
git commit -m "Add settings model with battery and WiFi list rules

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

---

### Task 4: Alert engine

**Files:**
- Create: `src/core/AlertEngine.h`, `src/core/AlertEngine.cpp`
- Test: `test/test_alerts/test_main.cpp`

**Interfaces:**
- Consumes: `BatteryReading` (Task 1), `AlertLimits` (Task 3).
- Produces: `enum class AlertKind : uint8_t {SocLow, CellLow, CellHigh, CellSpread, TempHigh, NoReply, Count}`, `kAlertKinds`, `const char* alertLabel(AlertKind)`, `struct AlertState {std::array<bool,6> active; uint8_t missed; bool any() const; bool isActive(AlertKind) const; AlertKind firstActive() const;}`, `std::vector<AlertKind> evaluateAlerts(AlertState&, const AlertLimits&, const BatteryReading* /*nullptr = no reply*/)` returning alerts that fired on this poll.

- [ ] **Step 1: Write the failing tests** — `test/test_alerts/test_main.cpp`

```cpp
#include <unity.h>
#include "core/AlertEngine.h"

using namespace bms;

void setUp() {}
void tearDown() {}

static BatteryReading reading(int soc, std::vector<uint16_t> cells, int8_t temp = 25) {
  BatteryReading r;
  r.soc_pct = static_cast<uint8_t>(soc);
  r.cell_count = static_cast<uint8_t>(cells.size());
  for (size_t i = 0; i < cells.size(); i++) r.cells_mv[i] = cells[i];
  r.temps_c.fill(temp);
  return r;
}

static const std::vector<uint16_t> kHealthy = {3330, 3340, 3335, 3332};

void test_healthy_reading_raises_nothing() {
  AlertState st;
  AlertLimits lim;
  auto r = reading(80, kHealthy);
  TEST_ASSERT_EQUAL(0, evaluateAlerts(st, lim, &r).size());
  TEST_ASSERT_FALSE(st.any());
}

void test_soc_low_fires_once_and_clears_with_margin() {
  AlertState st;
  AlertLimits lim;
  auto low = reading(19, kHealthy);
  auto fired = evaluateAlerts(st, lim, &low);
  TEST_ASSERT_EQUAL(1, fired.size());
  TEST_ASSERT_EQUAL(static_cast<int>(AlertKind::SocLow), static_cast<int>(fired[0]));
  TEST_ASSERT_EQUAL(0, evaluateAlerts(st, lim, &low).size());  // no repeat
  auto edge = reading(21, kHealthy);
  evaluateAlerts(st, lim, &edge);
  TEST_ASSERT_TRUE(st.isActive(AlertKind::SocLow));  // inside the margin
  auto ok = reading(22, kHealthy);
  evaluateAlerts(st, lim, &ok);
  TEST_ASSERT_FALSE(st.isActive(AlertKind::SocLow));
  TEST_ASSERT_EQUAL(1, evaluateAlerts(st, lim, &low).size());  // fires again
}

void test_cell_low_and_high() {
  AlertState st;
  AlertLimits lim;
  auto low = reading(50, {2990, 3300, 3300, 3300});
  evaluateAlerts(st, lim, &low);
  TEST_ASSERT_TRUE(st.isActive(AlertKind::CellLow));
  auto near = reading(50, {3010, 3020, 3020, 3020});
  evaluateAlerts(st, lim, &near);
  TEST_ASSERT_TRUE(st.isActive(AlertKind::CellLow));
  auto back = reading(50, {3020, 3030, 3030, 3030});
  evaluateAlerts(st, lim, &back);
  TEST_ASSERT_FALSE(st.isActive(AlertKind::CellLow));

  auto high = reading(100, {3660, 3600, 3600, 3600});
  evaluateAlerts(st, lim, &high);
  TEST_ASSERT_TRUE(st.isActive(AlertKind::CellHigh));
  auto high2 = reading(100, {3640, 3600, 3600, 3600});
  evaluateAlerts(st, lim, &high2);
  TEST_ASSERT_TRUE(st.isActive(AlertKind::CellHigh));
  auto okHigh = reading(100, {3630, 3600, 3600, 3600});
  evaluateAlerts(st, lim, &okHigh);
  TEST_ASSERT_FALSE(st.isActive(AlertKind::CellHigh));
}

void test_spread_and_temperature() {
  AlertState st;
  AlertLimits lim;
  auto wide = reading(50, {3300, 3401, 3350, 3350});  // 101 mV
  evaluateAlerts(st, lim, &wide);
  TEST_ASSERT_TRUE(st.isActive(AlertKind::CellSpread));
  auto mid = reading(50, {3300, 3385, 3350, 3350});  // 85 mV: inside the margin
  evaluateAlerts(st, lim, &mid);
  TEST_ASSERT_TRUE(st.isActive(AlertKind::CellSpread));
  auto tight = reading(50, {3300, 3380, 3350, 3350});  // 80 mV: clears
  evaluateAlerts(st, lim, &tight);
  TEST_ASSERT_FALSE(st.isActive(AlertKind::CellSpread));

  auto hot = reading(50, kHealthy, 51);
  evaluateAlerts(st, lim, &hot);
  TEST_ASSERT_TRUE(st.isActive(AlertKind::TempHigh));
  auto warm = reading(50, kHealthy, 49);
  evaluateAlerts(st, lim, &warm);
  TEST_ASSERT_TRUE(st.isActive(AlertKind::TempHigh));
  auto cool = reading(50, kHealthy, 48);
  evaluateAlerts(st, lim, &cool);
  TEST_ASSERT_FALSE(st.isActive(AlertKind::TempHigh));
}

void test_no_reply_after_missed_polls() {
  AlertState st;
  AlertLimits lim;  // missed_polls = 2
  TEST_ASSERT_EQUAL(0, evaluateAlerts(st, lim, nullptr).size());
  auto fired = evaluateAlerts(st, lim, nullptr);
  TEST_ASSERT_EQUAL(1, fired.size());
  TEST_ASSERT_EQUAL(static_cast<int>(AlertKind::NoReply), static_cast<int>(fired[0]));
  TEST_ASSERT_EQUAL(0, evaluateAlerts(st, lim, nullptr).size());
  auto r = reading(80, kHealthy);
  evaluateAlerts(st, lim, &r);
  TEST_ASSERT_FALSE(st.isActive(AlertKind::NoReply));
  TEST_ASSERT_EQUAL_UINT8(0, st.missed);
}

void test_first_active_and_labels() {
  AlertState st;
  TEST_ASSERT_EQUAL(static_cast<int>(AlertKind::Count), static_cast<int>(st.firstActive()));
  st.active[static_cast<size_t>(AlertKind::TempHigh)] = true;
  TEST_ASSERT_EQUAL(static_cast<int>(AlertKind::TempHigh), static_cast<int>(st.firstActive()));
  TEST_ASSERT_EQUAL_STRING("Too hot", alertLabel(AlertKind::TempHigh));
  TEST_ASSERT_EQUAL_STRING("No reply", alertLabel(AlertKind::NoReply));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_healthy_reading_raises_nothing);
  RUN_TEST(test_soc_low_fires_once_and_clears_with_margin);
  RUN_TEST(test_cell_low_and_high);
  RUN_TEST(test_spread_and_temperature);
  RUN_TEST(test_no_reply_after_missed_polls);
  RUN_TEST(test_first_active_and_labels);
  return UNITY_END();
}
```

- [ ] **Step 2: Run to see it fail**

Run: `pio test -e native -f test_alerts`
Expected: compile error, `core/AlertEngine.h` not found.

- [ ] **Step 3: Write `src/core/AlertEngine.h`**

```cpp
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>
#include "BatteryReading.h"
#include "Settings.h"

namespace bms {

enum class AlertKind : uint8_t { SocLow, CellLow, CellHigh, CellSpread, TempHigh, NoReply, Count };
constexpr size_t kAlertKinds = static_cast<size_t>(AlertKind::Count);

const char* alertLabel(AlertKind k);

struct AlertState {
  std::array<bool, kAlertKinds> active{};
  uint8_t missed = 0;

  bool any() const;
  bool isActive(AlertKind k) const { return active[static_cast<size_t>(k)]; }
  AlertKind firstActive() const;  // AlertKind::Count when none
};

// Applies one poll (reading == nullptr: no reply) and returns the alerts that fired.
std::vector<AlertKind> evaluateAlerts(AlertState& state, const AlertLimits& limits, const BatteryReading* reading);

}  // namespace bms
```

- [ ] **Step 4: Write `src/core/AlertEngine.cpp`**

```cpp
#include "AlertEngine.h"

namespace bms {
namespace {

constexpr int kSocMargin = 2;
constexpr int kMvMargin = 20;
constexpr int kTempMargin = 2;

void update(AlertState& s, AlertKind k, bool trigger, bool clear, std::vector<AlertKind>& fired) {
  bool& a = s.active[static_cast<size_t>(k)];
  if (!a && trigger) {
    a = true;
    fired.push_back(k);
  } else if (a && clear) {
    a = false;
  }
}

}  // namespace

const char* alertLabel(AlertKind k) {
  switch (k) {
    case AlertKind::SocLow: return "SOC low";
    case AlertKind::CellLow: return "Cell low";
    case AlertKind::CellHigh: return "Cell high";
    case AlertKind::CellSpread: return "Cells unbalanced";
    case AlertKind::TempHigh: return "Too hot";
    case AlertKind::NoReply: return "No reply";
    default: return "";
  }
}

bool AlertState::any() const {
  for (bool a : active)
    if (a) return true;
  return false;
}

AlertKind AlertState::firstActive() const {
  for (size_t i = 0; i < kAlertKinds; i++)
    if (active[i]) return static_cast<AlertKind>(i);
  return AlertKind::Count;
}

std::vector<AlertKind> evaluateAlerts(AlertState& s, const AlertLimits& l, const BatteryReading* r) {
  std::vector<AlertKind> fired;
  if (!r) {
    if (s.missed < 255) s.missed++;
    update(s, AlertKind::NoReply, s.missed >= l.missed_polls, false, fired);
    return fired;
  }
  s.missed = 0;
  update(s, AlertKind::NoReply, false, true, fired);

  const int soc = r->soc_pct;
  update(s, AlertKind::SocLow, soc < l.soc_low_pct, soc >= l.soc_low_pct + kSocMargin, fired);

  if (r->cell_count > 0) {
    const int lowMv = static_cast<int>(l.cell_low_v * 1000.0f + 0.5f);
    const int highMv = static_cast<int>(l.cell_high_v * 1000.0f + 0.5f);
    const int mn = r->cellMinMv();
    const int mx = r->cellMaxMv();
    const int spread = r->cellSpreadMv();
    update(s, AlertKind::CellLow, mn < lowMv, mn >= lowMv + kMvMargin, fired);
    update(s, AlertKind::CellHigh, mx > highMv, mx <= highMv - kMvMargin, fired);
    update(s, AlertKind::CellSpread, spread > l.cell_spread_mv, spread <= l.cell_spread_mv - kMvMargin, fired);
  }

  const int t = r->maxTempC();
  update(s, AlertKind::TempHigh, t > l.temp_high_c, t <= l.temp_high_c - kTempMargin, fired);
  return fired;
}

}  // namespace bms
```

- [ ] **Step 5: Run the tests**

Run: `pio test -e native -f test_alerts`
Expected: `6 test cases: 6 succeeded`.

- [ ] **Step 6: Commit**

```bash
git add src/core/AlertEngine.h src/core/AlertEngine.cpp test/test_alerts
git commit -m "Add alert engine with fire-once and hysteresis

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

---

### Task 5: CSV and text formatting

**Files:**
- Create: `src/core/CsvFormat.h`, `src/core/CsvFormat.cpp`, `src/core/TextFormat.h`, `src/core/TextFormat.cpp`
- Test: `test/test_format/test_main.cpp`

**Interfaces:**
- Consumes: `BatteryReading`, `proto::*` (Task 1, tests only).
- Produces: namespace `bms::csv`: `kCsvCells=16`, `std::string header()`, `std::string isoTime(const std::tm& local, int utcOffsetMin)`, `std::string dailyFileName(const std::tm& local)`, `std::string row(const std::string& isoTime, const std::string& name, const std::string& mac, const std::string& status, const BatteryReading* reading)`; `std::string bms::ageText(uint32_t seconds)`.

- [ ] **Step 1: Write the failing tests** — `test/test_format/test_main.cpp`

```cpp
#include <unity.h>
#include <algorithm>
#include "../fixtures/frames.h"
#include "core/CsvFormat.h"
#include "core/EcoWorthyProtocol.h"
#include "core/TextFormat.h"

using namespace bms;

void setUp() {}
void tearDown() {}

static BatteryReading fixtureReading() {
  BatteryReading r;
  proto::Frame f;
  auto info = fixtures::hex(fixtures::kInfo1A2B);
  proto::parseFrame(info.data(), info.size(), f);
  proto::decodeInfo(f.payload, r);
  auto cells = fixtures::hex(fixtures::kCells1A2B);
  proto::parseFrame(cells.data(), cells.size(), f);
  proto::decodeCells(f.payload, r);
  return r;
}

static std::tm sampleTime() {
  std::tm t{};
  t.tm_year = 126;  // 2026
  t.tm_mon = 11;    // December
  t.tm_mday = 17;
  t.tm_hour = 17;
  t.tm_min = 5;
  return t;
}

static int countChar(const std::string& s, char c) { return static_cast<int>(std::count(s.begin(), s.end(), c)); }

void test_header_has_38_columns() {
  const std::string h = csv::header();
  TEST_ASSERT_EQUAL(37, countChar(h, ','));
  TEST_ASSERT_EQUAL('\n', h.back());
  TEST_ASSERT_EQUAL(0, h.rfind("time,battery,mac,status,voltage_v", 0));
  TEST_ASSERT_TRUE(h.find(",cell16_v\n") != std::string::npos);
}

void test_iso_time_with_offsets() {
  TEST_ASSERT_EQUAL_STRING("2026-12-17T17:05:00-08:00", csv::isoTime(sampleTime(), -480).c_str());
  TEST_ASSERT_EQUAL_STRING("2026-12-17T17:05:00+05:30", csv::isoTime(sampleTime(), 330).c_str());
  TEST_ASSERT_EQUAL_STRING("2026-12-17T17:05:00+00:00", csv::isoTime(sampleTime(), 0).c_str());
}

void test_daily_file_name() {
  TEST_ASSERT_EQUAL_STRING("2026-12-17.csv", csv::dailyFileName(sampleTime()).c_str());
}

void test_row_for_fixture() {
  BatteryReading r = fixtureReading();
  const std::string row = csv::row("2026-12-17T17:05:00-08:00", "ECO1A2B", "aa:bb:cc:dd:ee:ff", "ok", &r);
  TEST_ASSERT_EQUAL_STRING(
      "2026-12-17T17:05:00-08:00,ECO1A2B,aa:bb:cc:dd:ee:ff,ok,13.350,0.000,0.00,99,100,19.89,20.00,0,"
      "21,26,26,26,22,26,4,3.331,3.345,14,3.332,3.345,3.343,3.331,,,,,,,,,,,,\n",
      row.c_str());
}

void test_error_row_has_empty_values() {
  const std::string row = csv::row("t", "ECO3C4D", "m", "timeout", nullptr);
  TEST_ASSERT_EQUAL(37, countChar(row, ','));
  TEST_ASSERT_EQUAL(0, row.rfind("t,ECO3C4D,m,timeout,,", 0));
}

void test_names_with_commas_are_quoted() {
  const std::string row = csv::row("t", "Van, rear", "m", "timeout", nullptr);
  TEST_ASSERT_EQUAL(0, row.rfind("t,\"Van, rear\",m,", 0));
}

void test_age_text() {
  TEST_ASSERT_EQUAL_STRING("just now", ageText(5).c_str());
  TEST_ASSERT_EQUAL_STRING("45 s ago", ageText(45).c_str());
  TEST_ASSERT_EQUAL_STRING("3 min ago", ageText(200).c_str());
  TEST_ASSERT_EQUAL_STRING("2 h ago", ageText(7300).c_str());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_header_has_38_columns);
  RUN_TEST(test_iso_time_with_offsets);
  RUN_TEST(test_daily_file_name);
  RUN_TEST(test_row_for_fixture);
  RUN_TEST(test_error_row_has_empty_values);
  RUN_TEST(test_names_with_commas_are_quoted);
  RUN_TEST(test_age_text);
  return UNITY_END();
}
```

- [ ] **Step 2: Run to see it fail**

Run: `pio test -e native -f test_format`
Expected: compile error, `core/CsvFormat.h` not found.

- [ ] **Step 3: Write `src/core/CsvFormat.h`**

```cpp
#pragma once
#include <ctime>
#include <string>
#include "BatteryReading.h"

namespace bms::csv {

constexpr int kCsvCells = 16;

std::string header();
std::string isoTime(const std::tm& local, int utcOffsetMin);  // 2026-12-17T17:05:00-08:00
std::string dailyFileName(const std::tm& local);              // 2026-12-17.csv
// reading == nullptr leaves the value columns empty.
std::string row(const std::string& isoTime, const std::string& name, const std::string& mac,
                const std::string& status, const BatteryReading* reading);

}  // namespace bms::csv
```

- [ ] **Step 4: Write `src/core/CsvFormat.cpp`**

```cpp
#include "CsvFormat.h"
#include <cstdio>

namespace bms::csv {
namespace {

std::string field(const std::string& v) {
  if (v.find_first_of(",\"\n") == std::string::npos) return v;
  std::string out = "\"";
  for (char c : v) {
    if (c == '"') out += '"';
    out += c;
  }
  return out + "\"";
}

std::string num(float v, int decimals) {
  char b[24];
  std::snprintf(b, sizeof b, "%.*f", decimals, static_cast<double>(v));
  return b;
}

std::string num(long v) { return std::to_string(v); }

}  // namespace

std::string header() {
  std::string h =
      "time,battery,mac,status,voltage_v,current_a,power_w,soc_pct,soh_pct,remaining_ah,full_ah,cycles,"
      "t1_c,t2_c,t3_c,t4_c,t_ambient_c,t_mos_c,cell_count,cell_min_v,cell_max_v,cell_spread_mv";
  for (int c = 1; c <= kCsvCells; c++) h += ",cell" + std::to_string(c) + "_v";
  return h + "\n";
}

std::string isoTime(const std::tm& t, int off) {
  char b[40];
  const char sign = off < 0 ? '-' : '+';
  const int a = off < 0 ? -off : off;
  std::snprintf(b, sizeof b, "%04d-%02d-%02dT%02d:%02d:%02d%c%02d:%02d", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday,
                t.tm_hour, t.tm_min, t.tm_sec, sign, a / 60, a % 60);
  return b;
}

std::string dailyFileName(const std::tm& t) {
  char b[20];
  std::snprintf(b, sizeof b, "%04d-%02d-%02d.csv", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
  return b;
}

std::string row(const std::string& time, const std::string& name, const std::string& mac, const std::string& status,
                const BatteryReading* r) {
  std::string out = field(time) + "," + field(name) + "," + field(mac) + "," + field(status);
  if (!r) return out + std::string(18 + kCsvCells, ',') + "\n";  // 18 value columns + cells
  out += "," + num(r->voltage_v, 3) + "," + num(r->current_a, 3) + "," + num(r->power_w, 2);
  out += "," + num(r->soc_pct) + "," + num(r->soh_pct);
  out += "," + num(r->remaining_ah, 2) + "," + num(r->full_ah, 2) + "," + num(r->cycles);
  for (int8_t t : r->temps_c) out += "," + num(t);
  out += "," + num(r->cell_count);
  if (r->cell_count) {
    out += "," + num(r->cellMinMv() / 1000.0f, 3) + "," + num(r->cellMaxMv() / 1000.0f, 3) + "," +
           num(r->cellSpreadMv());
  } else {
    out += ",,,";
  }
  for (int c = 0; c < kCsvCells; c++) {
    out += ",";
    if (c < r->cell_count) out += num(r->cells_mv[c] / 1000.0f, 3);
  }
  return out + "\n";
}

}  // namespace bms::csv
```

- [ ] **Step 5: Write `src/core/TextFormat.h` and `src/core/TextFormat.cpp`**

```cpp
// TextFormat.h
#pragma once
#include <cstdint>
#include <string>

namespace bms {
std::string ageText(uint32_t seconds);  // "just now", "45 s ago", "3 min ago", "2 h ago"
}
```

```cpp
// TextFormat.cpp
#include "TextFormat.h"

namespace bms {

std::string ageText(uint32_t s) {
  if (s < 10) return "just now";
  if (s < 60) return std::to_string(s) + " s ago";
  if (s < 3600) return std::to_string(s / 60) + " min ago";
  return std::to_string(s / 3600) + " h ago";
}

}  // namespace bms
```

- [ ] **Step 6: Run the tests**

Run: `pio test -e native -f test_format`
Expected: `7 test cases: 7 succeeded`.

- [ ] **Step 7: Commit**

```bash
git add src/core/CsvFormat.* src/core/TextFormat.* test/test_format
git commit -m "Add CSV row formatting and age text

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

---

### Task 6: MQTT payloads

**Files:**
- Create: `src/core/MqttPayloads.h`, `src/core/MqttPayloads.cpp`
- Test: `test/test_mqtt/test_main.cpp`

**Interfaces:**
- Consumes: `BatteryReading` (Task 1); ArduinoJson 7.
- Produces: namespace `bms::mqtt`: `struct Message {std::string topic, payload;}`, `std::string macId(const std::string& mac)`, `std::string statusTopic(const std::string& deviceId)`, `std::string stateTopic(const std::string& deviceId, const std::string& mac)`, `std::string stateJson(const BatteryReading&, const std::string& isoTime)`, `std::vector<Message> discovery(const std::string& deviceId, const std::string& name, const std::string& mac, uint8_t cellCount, int expireAfterS)`.

- [ ] **Step 1: Write the failing tests** — `test/test_mqtt/test_main.cpp`

```cpp
#include <unity.h>
#include <ArduinoJson.h>
#include "core/MqttPayloads.h"

using namespace bms;

void setUp() {}
void tearDown() {}

static BatteryReading sample() {
  BatteryReading r;
  r.voltage_v = 13.35f;
  r.current_a = -2.5f;
  r.power_w = -33.375f;
  r.soc_pct = 99;
  r.soh_pct = 100;
  r.remaining_ah = 19.89f;
  r.full_ah = 20.0f;
  r.cycles = 3;
  r.temps_c = {21, 26, 26, 26, 22, 26};
  r.cell_count = 4;
  r.cells_mv[0] = 3332;
  r.cells_mv[1] = 3345;
  r.cells_mv[2] = 3343;
  r.cells_mv[3] = 3331;
  return r;
}

void test_topics() {
  TEST_ASSERT_EQUAL_STRING("c0ffee011a2b", mqtt::macId("C0:FF:EE:01:1A:2B").c_str());
  TEST_ASSERT_EQUAL_STRING("bms-monitor/a1b2c3/status", mqtt::statusTopic("a1b2c3").c_str());
  TEST_ASSERT_EQUAL_STRING("bms-monitor/a1b2c3/c0ffee011a2b/state",
                           mqtt::stateTopic("a1b2c3", "c0:ff:ee:01:1a:2b").c_str());
}

void test_state_json() {
  const std::string json = mqtt::stateJson(sample(), "2026-12-17T17:05:00-08:00");
  JsonDocument d;
  TEST_ASSERT_TRUE(deserializeJson(d, json) == DeserializationError::Ok);
  TEST_ASSERT_EQUAL_STRING("2026-12-17T17:05:00-08:00", d["time"].as<const char*>());
  TEST_ASSERT_FLOAT_WITHIN(0.0005, 13.35, d["voltage_v"].as<double>());
  TEST_ASSERT_FLOAT_WITHIN(0.0005, -2.5, d["current_a"].as<double>());
  TEST_ASSERT_FLOAT_WITHIN(0.006, -33.38, d["power_w"].as<double>());
  TEST_ASSERT_EQUAL(99, d["soc_pct"].as<int>());
  TEST_ASSERT_EQUAL(22, d["t_ambient_c"].as<int>());
  TEST_ASSERT_EQUAL(14, d["cell_spread_mv"].as<int>());
  TEST_ASSERT_EQUAL(4, d["cells"].size());
  TEST_ASSERT_FLOAT_WITHIN(0.0005, 3.345, d["cells"][1].as<double>());
}

void test_discovery_messages() {
  auto msgs = mqtt::discovery("a1b2c3", "ECO1A2B", "c0:ff:ee:01:1a:2b", 4, 900);
  TEST_ASSERT_EQUAL(21, msgs.size());
  TEST_ASSERT_EQUAL_STRING("homeassistant/sensor/bms_c0ffee011a2b/voltage/config", msgs[0].topic.c_str());
  JsonDocument d;
  TEST_ASSERT_TRUE(deserializeJson(d, msgs[0].payload) == DeserializationError::Ok);
  TEST_ASSERT_EQUAL_STRING("Voltage", d["name"].as<const char*>());
  TEST_ASSERT_EQUAL_STRING("bms_c0ffee011a2b_voltage", d["unique_id"].as<const char*>());
  TEST_ASSERT_EQUAL_STRING("bms-monitor/a1b2c3/c0ffee011a2b/state", d["state_topic"].as<const char*>());
  TEST_ASSERT_EQUAL_STRING("{{ value_json.voltage_v }}", d["value_template"].as<const char*>());
  TEST_ASSERT_EQUAL_STRING("V", d["unit_of_measurement"].as<const char*>());
  TEST_ASSERT_EQUAL_STRING("voltage", d["device_class"].as<const char*>());
  TEST_ASSERT_EQUAL(900, d["expire_after"].as<int>());
  TEST_ASSERT_EQUAL_STRING("bms_c0ffee011a2b", d["device"]["identifiers"][0].as<const char*>());
  TEST_ASSERT_EQUAL_STRING("ECO1A2B", d["device"]["name"].as<const char*>());
  TEST_ASSERT_EQUAL_STRING("ECO-WORTHY", d["device"]["manufacturer"].as<const char*>());
  const auto& last = msgs.back();
  TEST_ASSERT_EQUAL_STRING("homeassistant/sensor/bms_c0ffee011a2b/cell4/config", last.topic.c_str());
  JsonDocument c;
  deserializeJson(c, last.payload);
  TEST_ASSERT_EQUAL_STRING("{{ value_json.cells[3] }}", c["value_template"].as<const char*>());
}

void test_discovery_without_cells() {
  auto msgs = mqtt::discovery("id", "B", "aa:bb:cc:dd:ee:ff", 0, 0);
  TEST_ASSERT_EQUAL(14, msgs.size());
  JsonDocument d;
  deserializeJson(d, msgs[0].payload);
  TEST_ASSERT_TRUE(d["expire_after"].isNull());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_topics);
  RUN_TEST(test_state_json);
  RUN_TEST(test_discovery_messages);
  RUN_TEST(test_discovery_without_cells);
  return UNITY_END();
}
```

- [ ] **Step 2: Run to see it fail**

Run: `pio test -e native -f test_mqtt`
Expected: compile error, `core/MqttPayloads.h` not found.

- [ ] **Step 3: Write `src/core/MqttPayloads.h`**

```cpp
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "BatteryReading.h"

namespace bms::mqtt {

struct Message {
  std::string topic;
  std::string payload;
};

std::string macId(const std::string& mac);  // "aa:bb:..." -> "aabb..."
std::string statusTopic(const std::string& deviceId);
std::string stateTopic(const std::string& deviceId, const std::string& mac);
std::string stateJson(const BatteryReading& r, const std::string& isoTime);
// Home Assistant discovery: 14 sensors, plus cell min/max/spread and one per cell when cellCount > 0.
std::vector<Message> discovery(const std::string& deviceId, const std::string& name, const std::string& mac,
                               uint8_t cellCount, int expireAfterS);

}  // namespace bms::mqtt
```

- [ ] **Step 4: Write `src/core/MqttPayloads.cpp`**

```cpp
#include "MqttPayloads.h"
#include <ArduinoJson.h>
#include <cctype>
#include <cmath>

namespace bms::mqtt {
namespace {

double round3(double v) { return std::round(v * 1000.0) / 1000.0; }
double round2(double v) { return std::round(v * 100.0) / 100.0; }

struct SensorDef {
  std::string key;
  std::string name;
  std::string unit;
  std::string deviceClass;
  std::string stateClass;
  std::string tpl;
};

const char* kTempKeys[kTempCount] = {"t1_c", "t2_c", "t3_c", "t4_c", "t_ambient_c", "t_mos_c"};

}  // namespace

std::string macId(const std::string& mac) {
  std::string out;
  for (char c : mac)
    if (c != ':') out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return out;
}

std::string statusTopic(const std::string& id) { return "bms-monitor/" + id + "/status"; }

std::string stateTopic(const std::string& id, const std::string& mac) {
  return "bms-monitor/" + id + "/" + macId(mac) + "/state";
}

std::string stateJson(const BatteryReading& r, const std::string& time) {
  JsonDocument d;
  d["time"] = time;
  d["voltage_v"] = round3(r.voltage_v);
  d["current_a"] = round3(r.current_a);
  d["power_w"] = round2(r.power_w);
  d["soc_pct"] = r.soc_pct;
  d["soh_pct"] = r.soh_pct;
  d["remaining_ah"] = round2(r.remaining_ah);
  d["full_ah"] = round2(r.full_ah);
  d["cycles"] = r.cycles;
  for (int i = 0; i < kTempCount; i++) d[kTempKeys[i]] = r.temps_c[i];
  d["cell_count"] = r.cell_count;
  if (r.cell_count) {
    d["cell_min_v"] = round3(r.cellMinMv() / 1000.0);
    d["cell_max_v"] = round3(r.cellMaxMv() / 1000.0);
    d["cell_spread_mv"] = r.cellSpreadMv();
  }
  JsonArray cells = d["cells"].to<JsonArray>();
  for (int i = 0; i < r.cell_count; i++) cells.add(round3(r.cells_mv[i] / 1000.0));
  std::string out;
  serializeJson(d, out);
  return out;
}

std::vector<Message> discovery(const std::string& id, const std::string& name, const std::string& mac,
                               uint8_t cellCount, int expireAfterS) {
  const std::string m = macId(mac);
  std::vector<SensorDef> defs = {
      {"voltage", "Voltage", "V", "voltage", "measurement", "{{ value_json.voltage_v }}"},
      {"current", "Current", "A", "current", "measurement", "{{ value_json.current_a }}"},
      {"power", "Power", "W", "power", "measurement", "{{ value_json.power_w }}"},
      {"soc", "State of charge", "%", "battery", "measurement", "{{ value_json.soc_pct }}"},
      {"soh", "State of health", "%", "", "measurement", "{{ value_json.soh_pct }}"},
      {"remaining", "Remaining capacity", "Ah", "", "measurement", "{{ value_json.remaining_ah }}"},
      {"full", "Full capacity", "Ah", "", "measurement", "{{ value_json.full_ah }}"},
      {"cycles", "Cycles", "", "", "total_increasing", "{{ value_json.cycles }}"},
      {"t1", "Temperature 1", "°C", "temperature", "measurement", "{{ value_json.t1_c }}"},
      {"t2", "Temperature 2", "°C", "temperature", "measurement", "{{ value_json.t2_c }}"},
      {"t3", "Temperature 3", "°C", "temperature", "measurement", "{{ value_json.t3_c }}"},
      {"t4", "Temperature 4", "°C", "temperature", "measurement", "{{ value_json.t4_c }}"},
      {"t_ambient", "Ambient temperature", "°C", "temperature", "measurement", "{{ value_json.t_ambient_c }}"},
      {"t_mos", "MOSFET temperature", "°C", "temperature", "measurement", "{{ value_json.t_mos_c }}"},
  };
  if (cellCount > 0) {
    defs.push_back({"cell_min", "Cell min", "V", "voltage", "measurement", "{{ value_json.cell_min_v }}"});
    defs.push_back({"cell_max", "Cell max", "V", "voltage", "measurement", "{{ value_json.cell_max_v }}"});
    defs.push_back({"cell_spread", "Cell spread", "mV", "voltage", "measurement", "{{ value_json.cell_spread_mv }}"});
    for (int i = 0; i < cellCount; i++) {
      const std::string n = std::to_string(i + 1);
      defs.push_back({"cell" + n, "Cell " + n, "V", "voltage", "measurement",
                      "{{ value_json.cells[" + std::to_string(i) + "] }}"});
    }
  }

  std::vector<Message> out;
  for (const auto& def : defs) {
    JsonDocument d;
    d["name"] = def.name;
    d["unique_id"] = "bms_" + m + "_" + def.key;
    d["state_topic"] = stateTopic(id, mac);
    d["value_template"] = def.tpl;
    if (!def.unit.empty()) d["unit_of_measurement"] = def.unit;
    if (!def.deviceClass.empty()) d["device_class"] = def.deviceClass;
    if (!def.stateClass.empty()) d["state_class"] = def.stateClass;
    if (expireAfterS > 0) d["expire_after"] = expireAfterS;
    JsonObject dev = d["device"].to<JsonObject>();
    dev["identifiers"].to<JsonArray>().add("bms_" + m);
    dev["name"] = name;
    dev["manufacturer"] = "ECO-WORTHY";
    dev["model"] = "BMS";
    std::string payload;
    serializeJson(d, payload);
    out.push_back({"homeassistant/sensor/bms_" + m + "/" + def.key + "/config", payload});
  }
  return out;
}

}  // namespace bms::mqtt
```

- [ ] **Step 5: Run the tests**

Run: `pio test -e native -f test_mqtt`
Expected: `4 test cases: 4 succeeded`.

- [ ] **Step 6: Commit**

```bash
git add src/core/MqttPayloads.* test/test_mqtt
git commit -m "Add Home Assistant discovery and state payloads

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

---

### Task 7: Captive-portal page and form handling

**Files:**
- Create: `src/core/PortalPage.h`, `src/core/PortalPage.cpp`
- Test: `test/test_portal/test_main.cpp`

**Interfaces:**
- Consumes: `Settings`, `kMaxWifi` (Task 3).
- Produces: namespace `bms::portal`: `std::string htmlEscape(const std::string&)`, `std::string formPage(const Settings&, const std::vector<std::string>& visibleSsids, const std::string& notice = "", const std::string& pendingSsid = "")`, `std::string savedPage(const std::string& message)`, `enum class ApplyResult {Saved, NeedsReplaceChoice, Invalid}`, `const char* resultMessage(ApplyResult)`, `ApplyResult applyForm(Settings&, const std::map<std::string, std::string>& form)`. (Review fix: replace radios are not preselected; MQTT fields apply even when a replace choice is needed; SSID ≤ 32 and WiFi password 8–64 or empty are enforced.) Form fields: `ssid, pass, replace, mqtt_enabled, mqtt_host, mqtt_port, mqtt_user, mqtt_pass, mqtt_on_battery`.

- [ ] **Step 1: Write the failing tests** — `test/test_portal/test_main.cpp`

```cpp
#include <unity.h>
#include "core/PortalPage.h"

using namespace bms;

void setUp() {}
void tearDown() {}

static bool contains(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }

void test_html_escape() {
  TEST_ASSERT_EQUAL_STRING("a&amp;b&lt;c&gt;&quot;d&#39;", portal::htmlEscape("a&b<c>\"d'").c_str());
}

void test_form_lists_visible_networks_escaped() {
  Settings s;
  const std::string page = portal::formPage(s, {"Home", "<evil>"});
  TEST_ASSERT_TRUE(contains(page, "<option value=\"Home\">"));
  TEST_ASSERT_TRUE(contains(page, "&lt;evil&gt;"));
  TEST_ASSERT_FALSE(contains(page, "<evil>"));
}

void test_form_never_shows_saved_passwords() {
  Settings s;
  s.addOrUpdateWifi("Home", "wifisecret");
  s.mqtt.pass = "mqttsecret";
  const std::string page = portal::formPage(s, {});
  TEST_ASSERT_FALSE(contains(page, "wifisecret"));
  TEST_ASSERT_FALSE(contains(page, "mqttsecret"));
  TEST_ASSERT_TRUE(contains(page, "Home"));
}

void test_full_list_offers_replacement() {
  Settings s;
  for (int i = 0; i < kMaxWifi; i++) s.addOrUpdateWifi("Net" + std::to_string(i), "p");
  const std::string page = portal::formPage(s, {});
  TEST_ASSERT_TRUE(contains(page, "name=replace value=7"));
}

void test_apply_adds_network_and_mqtt() {
  Settings s;
  s.mqtt.pass = "old";
  auto r = portal::applyForm(s, {{"ssid", "Home"},
                                 {"pass", "pw"},
                                 {"mqtt_enabled", "on"},
                                 {"mqtt_host", "10.0.0.2"},
                                 {"mqtt_port", "1884"},
                                 {"mqtt_user", "ha"},
                                 {"mqtt_pass", ""}});
  TEST_ASSERT_EQUAL(static_cast<int>(portal::ApplyResult::Saved), static_cast<int>(r));
  TEST_ASSERT_EQUAL(1, s.wifi.size());
  TEST_ASSERT_EQUAL_STRING("pw", s.wifi[0].pass.c_str());
  TEST_ASSERT_TRUE(s.mqtt.enabled);
  TEST_ASSERT_EQUAL_STRING("10.0.0.2", s.mqtt.host.c_str());
  TEST_ASSERT_EQUAL(1884, s.mqtt.port);
  TEST_ASSERT_EQUAL_STRING("ha", s.mqtt.user.c_str());
  TEST_ASSERT_EQUAL_STRING("old", s.mqtt.pass.c_str());  // empty keeps the saved password
  TEST_ASSERT_FALSE(s.mqtt.on_battery);                   // unchecked box
}

void test_apply_updates_known_network() {
  Settings s;
  s.addOrUpdateWifi("Home", "a");
  portal::applyForm(s, {{"ssid", "Home"}, {"pass", "b"}});
  TEST_ASSERT_EQUAL(1, s.wifi.size());
  TEST_ASSERT_EQUAL_STRING("b", s.wifi[0].pass.c_str());
}

void test_apply_full_list_needs_choice_then_replaces() {
  Settings s;
  for (int i = 0; i < kMaxWifi; i++) s.addOrUpdateWifi("Net" + std::to_string(i), "p");
  auto r = portal::applyForm(s, {{"ssid", "Cafe"}, {"pass", "c"}});
  TEST_ASSERT_EQUAL(static_cast<int>(portal::ApplyResult::NeedsReplaceChoice), static_cast<int>(r));
  TEST_ASSERT_EQUAL_STRING("Net2", s.wifi[2].ssid.c_str());
  r = portal::applyForm(s, {{"ssid", "Cafe"}, {"pass", "c"}, {"replace", "2"}});
  TEST_ASSERT_EQUAL(static_cast<int>(portal::ApplyResult::Saved), static_cast<int>(r));
  TEST_ASSERT_EQUAL_STRING("Cafe", s.wifi[2].ssid.c_str());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_html_escape);
  RUN_TEST(test_form_lists_visible_networks_escaped);
  RUN_TEST(test_form_never_shows_saved_passwords);
  RUN_TEST(test_full_list_offers_replacement);
  RUN_TEST(test_apply_adds_network_and_mqtt);
  RUN_TEST(test_apply_updates_known_network);
  RUN_TEST(test_apply_full_list_needs_choice_then_replaces);
  return UNITY_END();
}
```

- [ ] **Step 2: Run to see it fail**

Run: `pio test -e native -f test_portal`
Expected: compile error, `core/PortalPage.h` not found.

- [ ] **Step 3: Write `src/core/PortalPage.h`**

```cpp
#pragma once
#include <map>
#include <string>
#include <vector>
#include "Settings.h"

namespace bms::portal {

std::string htmlEscape(const std::string& s);
std::string formPage(const Settings& s, const std::vector<std::string>& visibleSsids);
std::string savedPage(const std::string& message);

enum class ApplyResult { Saved, NeedsReplaceChoice };

// Applies a submitted form. An empty ssid leaves the WiFi list alone; an empty
// mqtt_pass keeps the saved MQTT password; missing checkboxes mean "off".
ApplyResult applyForm(Settings& s, const std::map<std::string, std::string>& form);

}  // namespace bms::portal
```

- [ ] **Step 4: Write `src/core/PortalPage.cpp`**

```cpp
#include "PortalPage.h"
#include <cstdlib>

namespace bms::portal {
namespace {

const char* kHead =
    "<!DOCTYPE html><html><head><meta charset=utf-8>"
    "<meta name=viewport content='width=device-width,initial-scale=1'><title>BMS Monitor setup</title>"
    "<style>body{font-family:sans-serif;max-width:420px;margin:auto;padding:12px}"
    "label{display:block;margin-top:10px}input{width:100%;padding:8px;box-sizing:border-box}"
    "input[type=checkbox],input[type=radio]{width:auto}button{margin-top:16px;padding:12px;width:100%}"
    "</style></head><body><h2>BMS Monitor setup</h2>";

}  // namespace

std::string htmlEscape(const std::string& s) {
  std::string out;
  for (char c : s) {
    switch (c) {
      case '&': out += "&amp;"; break;
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      case '"': out += "&quot;"; break;
      case '\'': out += "&#39;"; break;
      default: out += c;
    }
  }
  return out;
}

std::string formPage(const Settings& s, const std::vector<std::string>& visible) {
  std::string h = kHead;
  h += "<form method=post action=/save><h3>WiFi</h3>";
  h += "<label>Network<input name=ssid list=nets autocomplete=off></label><datalist id=nets>";
  for (const auto& n : visible) h += "<option value=\"" + htmlEscape(n) + "\">";
  h += "</datalist><label>Password<input name=pass type=password></label>";
  if (!s.wifi.empty()) {
    h += "<p>Saved networks (" + std::to_string(s.wifi.size()) + "/" + std::to_string(kMaxWifi) + "):</p>";
    if (static_cast<int>(s.wifi.size()) >= kMaxWifi) {
      h += "<p>The list is full. Choose the network to replace:</p>";
      for (size_t i = 0; i < s.wifi.size(); i++)
        h += "<label><input type=radio name=replace value=" + std::to_string(i) + (i == 0 ? " checked" : "") +
             "> " + htmlEscape(s.wifi[i].ssid) + "</label>";
    } else {
      h += "<ul>";
      for (const auto& w : s.wifi) h += "<li>" + htmlEscape(w.ssid) + "</li>";
      h += "</ul>";
    }
  }
  const MqttSettings& m = s.mqtt;
  h += "<h3>MQTT (Home Assistant)</h3>";
  h += std::string("<label><input type=checkbox name=mqtt_enabled") + (m.enabled ? " checked" : "") +
       "> Enabled</label>";
  h += "<label>Broker host<input name=mqtt_host value=\"" + htmlEscape(m.host) + "\"></label>";
  h += "<label>Port<input name=mqtt_port type=number value=\"" + std::to_string(m.port) + "\"></label>";
  h += "<label>User<input name=mqtt_user value=\"" + htmlEscape(m.user) + "\"></label>";
  h += "<label>Password (leave empty to keep)<input name=mqtt_pass type=password></label>";
  h += std::string("<label><input type=checkbox name=mqtt_on_battery") + (m.on_battery ? " checked" : "") +
       "> Publish while on battery</label>";
  h += "<button type=submit>Save</button></form></body></html>";
  return h;
}

std::string savedPage(const std::string& message) {
  return std::string(kHead) + "<p>" + htmlEscape(message) + "</p></body></html>";
}

ApplyResult applyForm(Settings& s, const std::map<std::string, std::string>& form) {
  auto get = [&form](const char* k) {
    auto it = form.find(k);
    return it == form.end() ? std::string() : it->second;
  };
  const std::string ssid = get("ssid");
  if (!ssid.empty()) {
    if (s.addOrUpdateWifi(ssid, get("pass")) == WifiAddResult::Full) {
      const std::string rep = get("replace");
      if (rep.empty()) return ApplyResult::NeedsReplaceChoice;
      if (!s.replaceWifi(std::strtoul(rep.c_str(), nullptr, 10), ssid, get("pass")))
        return ApplyResult::NeedsReplaceChoice;
    }
  }
  s.mqtt.enabled = form.count("mqtt_enabled") > 0;
  s.mqtt.host = get("mqtt_host");
  const int port = std::atoi(get("mqtt_port").c_str());
  if (port > 0 && port <= 65535) s.mqtt.port = static_cast<uint16_t>(port);
  s.mqtt.user = get("mqtt_user");
  const std::string pass = get("mqtt_pass");
  if (!pass.empty()) s.mqtt.pass = pass;
  s.mqtt.on_battery = form.count("mqtt_on_battery") > 0;
  return ApplyResult::Saved;
}

}  // namespace bms::portal
```

- [ ] **Step 5: Run the tests, then the whole native suite**

Run: `pio test -e native -f test_portal` — Expected: `7 test cases: 7 succeeded`.
Run: `pio test -e native` — Expected: every suite passes (protocol, ini, settings, alerts, format, mqtt, portal).

- [ ] **Step 6: Commit**

```bash
git add src/core/PortalPage.* test/test_portal
git commit -m "Add captive-portal page and form handling

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

---

### Task 8: BLE client, scanner and serial console (first flash)

**Files:**
- Create: `src/hw/Console.h`, `src/hw/Console.cpp`, `src/hw/BmsClient.h`, `src/hw/BmsClient.cpp`, `src/hw/BmsScanner.h`, `src/hw/BmsScanner.cpp`, `tools/serial_cmd.py`
- Modify: `src/main.cpp` (replace the placeholder with the bring-up console)

**Interfaces:**
- Consumes: `proto::*`, `BatteryReading` (Task 1), `BatteryEntry`, `normalizeMac` (Task 3).
- Produces: `bms::console::Args` (= `std::vector<std::string>`), `console::add(name, help, std::function<void(const Args&)>)`, `console::loop()`; `enum class bms::PollError {None, ConnectFailed, NoService, Timeout, BadFrame}`, `const char* pollErrorCode(PollError)` (`ok`, `not_found`, `no_service`, `timeout`, `bad_checksum`), `struct PollResult {PollError error; BatteryReading reading;}`, `PollResult pollBattery(const BatteryEntry&)`; `struct FoundDevice {std::string name, mac; uint8_t addr_type; int rssi; bool eco;}`, `std::vector<FoundDevice> scanForBatteries(uint32_t durationMs, bool ecoOnly)`. `NimBLEDevice::init()` must run once before scanning or polling.

- [ ] **Step 1: Write `src/hw/Console.h` and `src/hw/Console.cpp`**

```cpp
// Console.h
#pragma once
#include <functional>
#include <string>
#include <vector>

namespace bms::console {

using Args = std::vector<std::string>;  // Args[0] is the command name
using Handler = std::function<void(const Args&)>;

void add(const std::string& name, const std::string& help, Handler handler);
void loop();  // reads Serial and runs complete lines

}  // namespace bms::console
```

```cpp
// Console.cpp
#include "Console.h"
#include <Arduino.h>
#include <map>
#include <sstream>

namespace bms::console {
namespace {

struct Command {
  std::string help;
  Handler handler;
};

std::map<std::string, Command>& commands() {
  static std::map<std::string, Command> c;
  return c;
}

std::string g_line;

void run(const std::string& line) {
  std::istringstream in(line);
  Args args;
  std::string word;
  while (in >> word) args.push_back(word);
  if (args.empty()) return;
  if (args[0] == "help") {
    for (const auto& kv : commands()) Serial.printf("  %s\n", kv.second.help.c_str());
    return;
  }
  auto it = commands().find(args[0]);
  if (it == commands().end()) {
    Serial.printf("unknown command '%s'; type help\n", args[0].c_str());
    return;
  }
  it->second.handler(args);
}

}  // namespace

void add(const std::string& name, const std::string& help, Handler handler) { commands()[name] = {help, handler}; }

void loop() {
  while (Serial.available()) {
    const char c = static_cast<char>(Serial.read());
    if (c == '\r') continue;
    if (c == '\n') {
      const std::string line = g_line;
      g_line.clear();
      run(line);
    } else if (g_line.size() < 200) {
      g_line += c;
    }
  }
}

}  // namespace bms::console
```

- [ ] **Step 2: Write `src/hw/BmsClient.h`**

```cpp
#pragma once
#include "core/BatteryReading.h"
#include "core/Settings.h"

namespace bms {

enum class PollError { None, ConnectFailed, NoService, Timeout, BadFrame };
const char* pollErrorCode(PollError e);  // CSV status: ok, not_found, no_service, timeout, bad_checksum

struct PollResult {
  PollError error = PollError::None;
  BatteryReading reading;
};

// Connects, sends 0x00, 0x21, 0x22, disconnects. Blocks; about 25 s at worst.
PollResult pollBattery(const BatteryEntry& battery);

}  // namespace bms
```

- [ ] **Step 3: Write `src/hw/BmsClient.cpp`**

```cpp
#include "BmsClient.h"
#include <Arduino.h>
#include <NimBLEDevice.h>
#include <mutex>
#include "core/EcoWorthyProtocol.h"

namespace bms {
namespace {

constexpr uint32_t kConnectTimeoutMs = 15000;
constexpr uint32_t kReplyTimeoutMs = 3000;

std::mutex g_mutex;  // the notify callback runs on the NimBLE host task
proto::FrameAssembler g_assembler;

void onNotify(NimBLERemoteCharacteristic*, uint8_t* data, size_t len, bool) {
  std::lock_guard<std::mutex> lock(g_mutex);
  g_assembler.feed(data, len);
}

PollError exchange(NimBLERemoteCharacteristic* tx, uint8_t cmd, proto::Frame& out) {
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_assembler.reset();
  }
  const auto req = proto::buildRequest(cmd);
  if (!tx->writeValue(req.data(), req.size(), true)) return PollError::Timeout;
  const uint32_t start = millis();
  while (millis() - start < kReplyTimeoutMs) {
    {
      std::lock_guard<std::mutex> lock(g_mutex);
      if (g_assembler.complete()) {
        const auto status = g_assembler.result(out);
        if (status != proto::ParseStatus::Ok) return PollError::BadFrame;
        if (out.cmd == cmd) return PollError::None;
        g_assembler.reset();  // a late reply to an earlier command; keep waiting
      }
    }
    delay(20);
  }
  return PollError::Timeout;
}

}  // namespace

const char* pollErrorCode(PollError e) {
  switch (e) {
    case PollError::None: return "ok";
    case PollError::ConnectFailed: return "not_found";
    case PollError::NoService: return "no_service";
    case PollError::Timeout: return "timeout";
    case PollError::BadFrame: return "bad_checksum";
  }
  return "error";
}

PollResult pollBattery(const BatteryEntry& b) {
  PollResult res;
  NimBLEClient* client = NimBLEDevice::createClient();
  if (!client) {
    res.error = PollError::ConnectFailed;
    return res;
  }
  client->setConnectTimeout(kConnectTimeoutMs);
  do {
    if (!client->connect(NimBLEAddress(b.mac, b.addr_type))) {
      res.error = PollError::ConnectFailed;
      break;
    }
    NimBLERemoteService* svc = client->getService(proto::kServiceUuid);
    NimBLERemoteCharacteristic* tx = svc ? svc->getCharacteristic(proto::kWriteUuid) : nullptr;
    NimBLERemoteCharacteristic* rx = svc ? svc->getCharacteristic(proto::kNotifyUuid) : nullptr;
    if (!tx || !rx || !rx->subscribe(true, onNotify)) {
      res.error = PollError::NoService;
      break;
    }
    delay(200);
    proto::Frame frame;
    exchange(tx, proto::kCmdHandshake, frame);  // the battery echoes it; a missing echo is harmless
    if ((res.error = exchange(tx, proto::kCmdInfo, frame)) != PollError::None) break;
    if (!proto::decodeInfo(frame.payload, res.reading)) {
      res.error = PollError::BadFrame;
      break;
    }
    if ((res.error = exchange(tx, proto::kCmdCells, frame)) != PollError::None) break;
    proto::decodeCells(frame.payload, res.reading);
  } while (false);
  if (client->isConnected()) client->disconnect();
  NimBLEDevice::deleteClient(client);
  return res;
}

}  // namespace bms
```

- [ ] **Step 4: Write `src/hw/BmsScanner.h` and `src/hw/BmsScanner.cpp`**

```cpp
// BmsScanner.h
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace bms {

struct FoundDevice {
  std::string name;
  std::string mac;  // lower case
  uint8_t addr_type = 0;
  int rssi = 0;
  bool eco = false;
};

// Active scan. Eco-Worthy devices first, then strongest signal.
std::vector<FoundDevice> scanForBatteries(uint32_t durationMs, bool ecoOnly);

}  // namespace bms
```

```cpp
// BmsScanner.cpp
#include "BmsScanner.h"
#include <NimBLEDevice.h>
#include <algorithm>
#include "core/EcoWorthyProtocol.h"
#include "core/Settings.h"

namespace bms {

std::vector<FoundDevice> scanForBatteries(uint32_t durationMs, bool ecoOnly) {
  NimBLEScan* scan = NimBLEDevice::getScan();
  scan->setActiveScan(true);
  scan->setInterval(100);
  scan->setWindow(99);
  NimBLEScanResults results = scan->getResults(durationMs, false);
  const NimBLEUUID service(proto::kServiceUuid);
  std::vector<FoundDevice> out;
  for (int i = 0; i < results.getCount(); i++) {
    const NimBLEAdvertisedDevice* d = results.getDevice(i);
    FoundDevice f;
    f.name = d->getName();
    f.mac = normalizeMac(d->getAddress().toString());
    f.addr_type = d->getAddress().getType();
    f.rssi = d->getRSSI();
    f.eco = proto::looksLikeEcoWorthy(f.name, d->isAdvertisingService(service));
    if (!ecoOnly || f.eco) out.push_back(f);
  }
  scan->clearResults();
  std::sort(out.begin(), out.end(), [](const FoundDevice& a, const FoundDevice& b) {
    if (a.eco != b.eco) return a.eco;
    return a.rssi > b.rssi;
  });
  return out;
}

}  // namespace bms
```

- [ ] **Step 5: Write the bring-up `src/main.cpp`** (replaces the placeholder; Task 14 replaces it with the App)

```cpp
// Bring-up firmware: a serial console for testing the hardware modules one at a time.
// Task 14 replaces this file with the App.
#include <M5Unified.h>
#include <NimBLEDevice.h>
#include "hw/BmsClient.h"
#include "hw/BmsScanner.h"
#include "hw/Console.h"

using namespace bms;

static std::vector<FoundDevice> g_found;

static void printReading(const BatteryReading& r) {
  Serial.printf("  %.3f V  %.3f A  %.2f W  SOC %u%%  SOH %u%%  %.2f/%.2f Ah  cycles %u\n", r.voltage_v,
                r.current_a, r.power_w, r.soc_pct, r.soh_pct, r.remaining_ah, r.full_ah, r.cycles);
  Serial.printf("  temps %d %d %d %d  ambient %d  mos %d\n", r.temps_c[0], r.temps_c[1], r.temps_c[2], r.temps_c[3],
                r.temps_c[4], r.temps_c[5]);
  Serial.print("  cells");
  for (int i = 0; i < r.cell_count; i++) Serial.printf(" %.3f", r.cells_mv[i] / 1000.0f);
  Serial.printf("  (spread %u mV)\n", r.cellSpreadMv());
}

void setup() {
  auto cfg = M5.config();
  M5.begin(cfg);
  NimBLEDevice::init("BMS-Monitor");
  M5.Display.setFont(&fonts::FreeSansBold9pt7b);
  M5.Display.drawString("BMS Monitor bring-up", 10, 10);

  console::add("scan", "scan [all]  - list batteries nearby", [](const console::Args& a) {
    const bool all = a.size() > 1 && a[1] == "all";
    g_found = scanForBatteries(6000, !all);
    for (size_t i = 0; i < g_found.size(); i++)
      Serial.printf("[%u] %-12s %s type %u %4d dBm%s\n", static_cast<unsigned>(i), g_found[i].name.c_str(),
                    g_found[i].mac.c_str(), g_found[i].addr_type, g_found[i].rssi, g_found[i].eco ? "  ECO" : "");
    Serial.printf("%u device(s)\n", static_cast<unsigned>(g_found.size()));
  });
  console::add("poll", "poll <n>    - read device n from the last scan", [](const console::Args& a) {
    const int n = a.size() > 1 ? atoi(a[1].c_str()) : -1;
    if (n < 0 || n >= static_cast<int>(g_found.size())) {
      Serial.println("usage: poll <n>  (run scan first)");
      return;
    }
    const FoundDevice& f = g_found[n];
    const BatteryEntry b{f.name, f.mac, f.addr_type};
    const uint32_t t0 = millis();
    const PollResult r = pollBattery(b);
    Serial.printf("%s: %s in %lu ms\n", b.name.c_str(), pollErrorCode(r.error),
                  static_cast<unsigned long>(millis() - t0));
    if (r.error == PollError::None) printReading(r.reading);
  });
  Serial.println("BMS Monitor bring-up. Type 'help'.");
}

void loop() {
  M5.update();
  console::loop();
  delay(10);
}
```

- [ ] **Step 6: Write `tools/serial_cmd.py`**

```python
"""Send console commands to the Core2 and print the replies.

Usage: serial_cmd.py PORT [--reset] [--listen S] [--wait S] "cmd" ["cmd" ...]
Run with /opt/homebrew/opt/platformio/libexec/bin/python (it has pyserial).
"""
import argparse
import sys
import time

import serial

ap = argparse.ArgumentParser()
ap.add_argument("port")
ap.add_argument("commands", nargs="*")
ap.add_argument("--wait", type=float, default=3.0, help="seconds to read after each command")
ap.add_argument("--listen", type=float, default=0.0, help="seconds to read before sending")
ap.add_argument("--reset", action="store_true", help="reset the board first")
a = ap.parse_args()

s = serial.Serial()
s.port, s.baudrate, s.timeout = a.port, 115200, 0.1
s.dtr = False  # keep IO0 high: normal boot
s.rts = False
s.open()
if a.reset:
    s.rts = True
    time.sleep(0.1)
    s.rts = False


def drain(seconds):
    end = time.time() + seconds
    while time.time() < end:
        data = s.read(4096)
        if data:
            sys.stdout.write(data.decode("utf-8", "replace"))
            sys.stdout.flush()


drain(a.listen)
for cmd in a.commands:
    s.write((cmd + "\n").encode())
    drain(a.wait)
s.close()
```

- [ ] **Step 7: Build, flash, and read the real batteries**

Run: `pio run -e core2 -t upload --upload-port $PORT`
Expected: `SUCCESS` (this first flash replaces the factory firmware; the backup is in `firmware-backup/`).

Run: `$PY tools/serial_cmd.py $PORT --reset --listen 3 --wait 10 scan`
Expected: two lines, `ECO1A2B` and `ECO3C4D`, each with a real MAC (`xx:xx:xx:xx:xx:xx`), address type and RSSI, tagged `ECO`.

Run: `$PY tools/serial_cmd.py $PORT --wait 10 scan "poll 0" "poll 1"`
Expected: `ok in <ms>` for both, voltage about 13.3–13.5 V, SOC near 99 %, 4 cells about 3.33–3.37 V — matching the Mac capture in the spec. If a poll fails, record the error code before changing anything.

- [ ] **Step 8: Commit**

```bash
git add src/hw/Console.* src/hw/BmsClient.* src/hw/BmsScanner.* src/main.cpp tools/serial_cmd.py
git commit -m "Add BLE scanner, battery poll and serial console; first on-device read

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

---

### Task 9: SD settings store, CSV logger and clock

**Files:**
- Create: `src/hw/SettingsStore.h`, `src/hw/SettingsStore.cpp`, `src/hw/CsvLogger.h`, `src/hw/CsvLogger.cpp`, `src/hw/TimeSync.h`, `src/hw/TimeSync.cpp`
- Modify: `src/main.cpp` (add commands)

**Interfaces:**
- Consumes: `Ini`, `Settings` (Tasks 2-3), `csv::*` (Task 5), `pollBattery` (Task 8).
- Produces: `class bms::SettingsStore {void begin(); Settings load(); bool save(const Settings&); bool ensureSd(bool forceRemount = false); bool sdMounted() const;}`; `bool bms::appendCsv(const std::tm& local, bool clockValid, const std::string& rows)`; namespace `bms::timesync`: `void beginFromRtc(const std::string& tz)`, `void startNtp(const std::string& tz)`, `void loop()`, `bool clockValid()`, `std::tm localNow(int* utcOffsetMin = nullptr)`, `std::string isoNow()`.

- [ ] **Step 1: Write `src/hw/SettingsStore.h` and `src/hw/SettingsStore.cpp`**

```cpp
// SettingsStore.h
#pragma once
#include "core/Ini.h"
#include "core/Settings.h"

namespace bms {

constexpr const char* kSdDir = "/bms-monitor";
constexpr const char* kLogDir = "/bms-monitor/logs";
constexpr const char* kConfigPath = "/bms-monitor/config.ini";

// config.ini on the SD card is the source of truth; NVS keeps a copy for when the card is missing.
class SettingsStore {
 public:
  void begin();                  // mounts the card
  Settings load();               // SD, else NVS, else defaults
  bool save(const Settings& s);  // writes NVS and SD; true when the SD copy was written
  bool ensureSd(bool forceRemount = false);  // mounts a card inserted after boot; remount after a failed write
  bool sdMounted() const { return sd_; }

 private:
  Ini ini_;
  bool sd_ = false;
  bool writeSd(const std::string& text);
};

}  // namespace bms
```

```cpp
// SettingsStore.cpp
#include "SettingsStore.h"
#include <Preferences.h>
#include <SD.h>
#include <SPI.h>

namespace bms {
namespace {

constexpr const char* kNvsNamespace = "bms";
constexpr const char* kNvsKey = "ini";

std::string readNvs() {
  Preferences p;
  p.begin(kNvsNamespace, true);
  const String s = p.getString(kNvsKey, "");
  p.end();
  return s.c_str();
}

void writeNvs(const std::string& text) {
  Preferences p;
  p.begin(kNvsNamespace, false);
  p.putString(kNvsKey, text.c_str());
  p.end();
}

}  // namespace

void SettingsStore::begin() { ensureSd(); }

bool SettingsStore::ensureSd(bool forceRemount) {
  if (sd_ && !forceRemount && SD.cardType() != CARD_NONE) return true;
  SD.end();
  sd_ = SD.begin(GPIO_NUM_4, SPI, 25000000);
  if (sd_) {
    if (!SD.exists(kSdDir)) SD.mkdir(kSdDir);
    if (!SD.exists(kLogDir)) SD.mkdir(kLogDir);
  }
  return sd_;
}

Settings SettingsStore::load() {
  std::string text;
  bool fromSd = false;
  if (sd_ && SD.exists(kConfigPath)) {
    File f = SD.open(kConfigPath, FILE_READ);
    if (f) {
      text = f.readString().c_str();
      f.close();
      fromSd = true;
    }
  }
  if (!fromSd) text = readNvs();
  ini_ = Ini::parse(text);
  Settings s = Settings::fromIni(ini_);
  if (fromSd) {
    writeNvs(text);  // mirror the user's file as is; no rewrite on boot
  } else {
    save(s);  // create config.ini from NVS or defaults
  }
  return s;
}

bool SettingsStore::save(const Settings& s) {
  s.toIni(ini_);
  const std::string text = ini_.serialize();
  writeNvs(text);
  return sd_ && writeSd(text);
}

bool SettingsStore::writeSd(const std::string& text) {
  const char* tmp = "/bms-monitor/config.tmp";
  File f = SD.open(tmp, FILE_WRITE);
  if (!f) return false;
  const size_t n = f.write(reinterpret_cast<const uint8_t*>(text.data()), text.size());
  f.close();
  if (n != text.size()) return false;
  SD.remove(kConfigPath);
  return SD.rename(tmp, kConfigPath);
}

}  // namespace bms
```

- [ ] **Step 2: Write `src/hw/CsvLogger.h` and `src/hw/CsvLogger.cpp`**

```cpp
// CsvLogger.h
#pragma once
#include <ctime>
#include <string>

namespace bms {
// Appends rows to /bms-monitor/logs/<date>.csv (or unsynced.csv), adding the header to new files.
bool appendCsv(const std::tm& local, bool clockValid, const std::string& rows);
}
```

```cpp
// CsvLogger.cpp
#include "CsvLogger.h"
#include <SD.h>
#include "core/CsvFormat.h"
#include "hw/SettingsStore.h"

namespace bms {

bool appendCsv(const std::tm& local, bool clockValid, const std::string& rows) {
  const std::string path =
      std::string(kLogDir) + "/" + (clockValid ? csv::dailyFileName(local) : std::string("unsynced.csv"));
  const bool isNew = !SD.exists(path.c_str());
  File f = SD.open(path.c_str(), FILE_APPEND);
  if (!f) return false;
  const std::string data = isNew ? csv::header() + rows : rows;
  const size_t n = f.write(reinterpret_cast<const uint8_t*>(data.data()), data.size());
  f.close();
  return n == data.size();
}

}  // namespace bms
```

- [ ] **Step 3: Write `src/hw/TimeSync.h` and `src/hw/TimeSync.cpp`**

```cpp
// TimeSync.h
#pragma once
#include <ctime>
#include <string>

namespace bms::timesync {
void beginFromRtc(const std::string& tz);  // RTC (UTC) -> system clock, then apply the time zone
void startNtp(const std::string& tz);      // after WiFi connects
void loop();                               // writes a fresh NTP time to the RTC
bool clockValid();                         // false until the clock has been set
std::tm localNow(int* utcOffsetMin = nullptr);
std::string isoNow();
}  // namespace bms::timesync
```

```cpp
// TimeSync.cpp
#include "TimeSync.h"
#include <M5Unified.h>
#include <esp_sntp.h>
#include <sys/time.h>
#include "core/CsvFormat.h"

namespace bms::timesync {
namespace {

volatile bool g_ntpFresh = false;

void onSync(struct timeval*) { g_ntpFresh = true; }  // lwIP task: no I2C here

int offsetMinutes(const std::tm& local) {
  char buf[8];
  if (std::strftime(buf, sizeof buf, "%z", &local) != 5) return 0;  // "+hhmm"
  const int v = std::atoi(buf + 1);
  const int mins = (v / 100) * 60 + v % 100;
  return buf[0] == '-' ? -mins : mins;
}

}  // namespace

void beginFromRtc(const std::string& tz) {
  M5.Rtc.setSystemTimeFromRtc();
  setenv("TZ", tz.c_str(), 1);
  tzset();
}

void startNtp(const std::string& tz) {
  sntp_set_time_sync_notification_cb(onSync);
  configTzTime(tz.c_str(), "pool.ntp.org", "time.google.com");
}

void loop() {
  if (!g_ntpFresh) return;
  g_ntpFresh = false;
  const time_t now = time(nullptr);
  std::tm utc;
  gmtime_r(&now, &utc);
  M5.Rtc.setDateTime(&utc);
  Serial.printf("clock synced: %s\n", isoNow().c_str());
}

bool clockValid() { return time(nullptr) > 1735689600; }  // after 2025-01-01

std::tm localNow(int* utcOffsetMin) {
  const time_t now = time(nullptr);
  std::tm t;
  localtime_r(&now, &t);
  if (utcOffsetMin) *utcOffsetMin = offsetMinutes(t);
  return t;
}

std::string isoNow() {
  int off = 0;
  const std::tm t = localNow(&off);
  return csv::isoTime(t, off);
}

}  // namespace bms::timesync
```

- [ ] **Step 4: Add console commands to `src/main.cpp`**

Add includes below the existing ones:

```cpp
#include "core/CsvFormat.h"
#include "hw/CsvLogger.h"
#include "hw/SettingsStore.h"
#include "hw/TimeSync.h"
#include <sys/time.h>
```

Add globals below `g_found`:

```cpp
static SettingsStore g_store;
static Settings g_settings;
```

In `setup()`, right after `NimBLEDevice::init("BMS-Monitor");`:

```cpp
  g_store.begin();
  g_settings = g_store.load();
  timesync::beginFromRtc(g_settings.timezone);
```

In `setup()`, before `Serial.println("BMS Monitor bring-up...")`:

```cpp
  console::add("config", "config      - SD state and saved settings", [](const console::Args&) {
    Serial.printf("sd %s, interval %d min, tz %s, %u wifi, mqtt %s\n", g_store.sdMounted() ? "mounted" : "MISSING",
                  g_settings.interval_min, g_settings.timezone.c_str(), static_cast<unsigned>(g_settings.wifi.size()),
                  g_settings.mqtt.enabled ? "on" : "off");
    for (const auto& b : g_settings.batteries)
      Serial.printf("  %s %s type %u\n", b.name.c_str(), b.mac.c_str(), b.addr_type);
  });
  console::add("pair", "pair <n>    - save device n from the last scan", [](const console::Args& a) {
    const int n = a.size() > 1 ? atoi(a[1].c_str()) : -1;
    if (n < 0 || n >= static_cast<int>(g_found.size())) {
      Serial.println("usage: pair <n>  (run scan first)");
      return;
    }
    const FoundDevice& f = g_found[n];
    const bool added = g_settings.addBattery({f.name.empty() ? f.mac : f.name, f.mac, f.addr_type});
    Serial.printf("%s; sd write %s\n", added ? "added" : "not added (full or saved)",
                  g_store.save(g_settings) ? "ok" : "FAILED");
  });
  console::add("time", "time        - show the clock", [](const console::Args&) {
    Serial.printf("%s valid=%d\n", timesync::isoNow().c_str(), timesync::clockValid());
  });
  console::add("settime", "settime <epoch> - set clock and RTC (UTC seconds)", [](const console::Args& a) {
    if (a.size() < 2) return;
    timeval tv{static_cast<time_t>(atoll(a[1].c_str())), 0};
    settimeofday(&tv, nullptr);
    std::tm utc;
    gmtime_r(&tv.tv_sec, &utc);
    M5.Rtc.setDateTime(&utc);
    Serial.printf("now %s\n", timesync::isoNow().c_str());
  });
  console::add("log", "log         - poll saved batteries and append CSV", [](const console::Args&) {
    int off = 0;
    const std::tm local = timesync::localNow(&off);
    const std::string iso = csv::isoTime(local, off);
    std::string rows;
    for (const auto& b : g_settings.batteries) {
      const PollResult r = pollBattery(b);
      rows += csv::row(iso, b.name, b.mac, pollErrorCode(r.error), r.error == PollError::None ? &r.reading : nullptr);
    }
    Serial.print(rows.c_str());
    Serial.printf("csv %s\n", g_store.ensureSd() && appendCsv(local, timesync::clockValid(), rows) ? "ok" : "FAILED");
  });
```

- [ ] **Step 5: Flash and test with the SD card inserted in the Core2**

Ask the user to move the SD card from the Mac to the Core2 first.

Run: `pio run -e core2 -t upload --upload-port $PORT`
Then: `/opt/homebrew/opt/platformio/libexec/bin/python tools/serial_cmd.py /dev/cu.usbserial-XXXX --reset --listen 3 --wait 10 config scan "pair 0" "pair 1" config`
Expected: `sd mounted`; after pairing, both batteries listed by `config` with their `ECO…` names; `sd write ok`.

Run: `$PY tools/serial_cmd.py $PORT --wait 3 "settime $(date +%s)" time`, then `$PY tools/serial_cmd.py $PORT --reset --listen 4 --wait 2 time`
Expected: `time` prints today's local time with `-08:00` and `valid=1`, and after the reset it still does (the RTC kept it).

Run: `$PY tools/serial_cmd.py $PORT --wait 25 log`
Expected: two CSV rows with `ok`, then `csv ok`.

Ask the user to put the card back in the Mac. Check `/Volumes/NO NAME/bms-monitor/config.ini` (two `[batteryN]` sections) and `/Volumes/NO NAME/bms-monitor/logs/<today>.csv` (header + 2 rows). Then the card goes back into the Core2.

- [ ] **Step 6: Commit**

```bash
git add src/hw/SettingsStore.* src/hw/CsvLogger.* src/hw/TimeSync.* src/main.cpp
git commit -m "Add SD config store, CSV logger and RTC/NTP clock

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

---

### Task 10: WiFi, captive portal and MQTT publisher

**Files:**
- Create: `src/hw/WifiManager.h`, `src/hw/WifiManager.cpp`, `src/hw/Portal.h`, `src/hw/Portal.cpp`, `src/hw/MqttPublisher.h`, `src/hw/MqttPublisher.cpp`
- Modify: `src/main.cpp` (add commands)

**Interfaces:**
- Consumes: `WifiEntry`, `rankKnownNetworks`, `MqttSettings`, `BatteryEntry` (Task 3), `portal::*` (Task 7), `mqtt::*` (Task 6), `timesync::startNtp` (Task 9).
- Produces: `class bms::WifiManager {bool connect(const std::vector<WifiEntry>&, uint32_t timeoutMs); bool connected() const; std::string ssid() const; std::string ip() const; void off();}`; `class bms::Portal {static constexpr const char* kApName = "BMS-Monitor-Setup"; void start(Settings*, std::function<void()> onSave); void loop(); void stop(); bool active() const;}`; `class bms::MqttPublisher {void setDeviceId(const std::string&); bool connect(const MqttSettings&); bool connected(); bool publishBattery(const BatteryEntry&, const BatteryReading&, const std::string& isoTime, int expireAfterS); void loop(); void disconnect();}`.

- [ ] **Step 1: Write `src/hw/WifiManager.h` and `src/hw/WifiManager.cpp`**

```cpp
// WifiManager.h
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "core/Settings.h"

namespace bms {

class WifiManager {
 public:
  // Scans, then tries known networks strongest first. Blocks up to timeoutMs.
  bool connect(const std::vector<WifiEntry>& known, uint32_t timeoutMs);
  bool connected() const;
  std::string ssid() const;
  std::string ip() const;  // "" when offline
  void off();
};

}  // namespace bms
```

```cpp
// WifiManager.cpp
#include "WifiManager.h"
#include <WiFi.h>
#include <algorithm>

namespace bms {

bool WifiManager::connect(const std::vector<WifiEntry>& known, uint32_t timeoutMs) {
  if (connected()) return true;
  if (known.empty()) return false;
  if (WiFi.getMode() == WIFI_OFF) WiFi.mode(WIFI_STA);  // keep AP+STA when the portal runs
  const int n = WiFi.scanNetworks();
  std::vector<std::pair<std::string, int>> seen;
  for (int i = 0; i < n; i++) seen.emplace_back(WiFi.SSID(i).c_str(), WiFi.RSSI(i));
  WiFi.scanDelete();
  const uint32_t start = millis();
  for (int idx : rankKnownNetworks(known, seen)) {
    const uint32_t left = timeoutMs - std::min(timeoutMs, static_cast<uint32_t>(millis() - start));
    if (left == 0) break;
    const uint32_t attemptMs = std::min<uint32_t>(left, 10000);
    WiFi.begin(known[idx].ssid.c_str(), known[idx].pass.c_str());
    const uint32_t attemptStart = millis();
    while (millis() - attemptStart < attemptMs && WiFi.status() != WL_CONNECTED) delay(100);
    if (WiFi.status() == WL_CONNECTED) return true;
    WiFi.disconnect();
  }
  return false;
}

bool WifiManager::connected() const { return WiFi.status() == WL_CONNECTED; }

std::string WifiManager::ssid() const { return connected() ? WiFi.SSID().c_str() : ""; }

std::string WifiManager::ip() const { return connected() ? WiFi.localIP().toString().c_str() : ""; }

void WifiManager::off() {
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
}

}  // namespace bms
```

- [ ] **Step 2: Write `src/hw/Portal.h` and `src/hw/Portal.cpp`**

```cpp
// Portal.h
#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "core/Settings.h"

class WebServer;
class DNSServer;

namespace bms {

// Setup hotspot with a DNS catch-all and one web form. Closes after a save or 10 minutes.
class Portal {
 public:
  static constexpr const char* kApName = "BMS-Monitor-Setup";
  Portal();
  ~Portal();
  void start(Settings* settings, std::function<void()> onSave);
  void loop();
  void stop();
  bool active() const { return active_; }

 private:
  bool active_ = false;
  uint32_t startedMs_ = 0;
  uint32_t closeAtMs_ = 0;
  Settings* settings_ = nullptr;
  std::function<void()> onSave_;
  std::vector<std::string> ssids_;
  std::unique_ptr<WebServer> web_;
  std::unique_ptr<DNSServer> dns_;
};

}  // namespace bms
```

```cpp
// Portal.cpp
#include "Portal.h"
#include <DNSServer.h>
#include <WebServer.h>
#include <WiFi.h>
#include <algorithm>
#include <map>
#include "core/PortalPage.h"

namespace bms {
namespace {
constexpr uint32_t kPortalTimeoutMs = 10UL * 60UL * 1000UL;
}

Portal::Portal() = default;
Portal::~Portal() { stop(); }

void Portal::start(Settings* settings, std::function<void()> onSave) {
  if (active_) return;
  settings_ = settings;
  onSave_ = std::move(onSave);
  WiFi.mode(WIFI_AP_STA);
  const int n = WiFi.scanNetworks();
  ssids_.clear();
  for (int i = 0; i < n; i++) {
    const std::string s = WiFi.SSID(i).c_str();
    if (!s.empty() && std::find(ssids_.begin(), ssids_.end(), s) == ssids_.end()) ssids_.push_back(s);
  }
  WiFi.scanDelete();
  WiFi.softAP(kApName);
  dns_.reset(new DNSServer());
  dns_->start(53, "*", WiFi.softAPIP());
  web_.reset(new WebServer(80));
  web_->on("/", HTTP_GET, [this] { web_->send(200, "text/html", portal::formPage(*settings_, ssids_).c_str()); });
  web_->on("/save", HTTP_POST, [this] {
    std::map<std::string, std::string> form;
    for (int i = 0; i < web_->args(); i++) form[web_->argName(i).c_str()] = web_->arg(i).c_str();
    const portal::ApplyResult result = portal::applyForm(*settings_, form);
    if (result != portal::ApplyResult::Saved) {  // re-show the form with the reason and the typed network name
      web_->send(200, "text/html",
                 portal::formPage(*settings_, ssids_, portal::resultMessage(result), form["ssid"]).c_str());
      return;
    }
    if (onSave_) onSave_();
    web_->send(200, "text/html", portal::savedPage("Saved. The monitor will now join the network.").c_str());
    closeAtMs_ = millis() + 3000;
  });
  web_->onNotFound([this] {
    web_->sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/");
    web_->send(302, "text/plain", "");
  });
  web_->begin();
  active_ = true;
  startedMs_ = millis();
  closeAtMs_ = 0;
  Serial.printf("portal: join WiFi '%s', open http://%s/\n", kApName, WiFi.softAPIP().toString().c_str());
}

void Portal::loop() {
  if (!active_) return;
  dns_->processNextRequest();
  web_->handleClient();
  if (closeAtMs_ != 0 && static_cast<int32_t>(millis() - closeAtMs_) >= 0) stop();
  else if (millis() - startedMs_ > kPortalTimeoutMs) stop();
}

void Portal::stop() {
  if (!active_) return;
  web_->stop();
  dns_->stop();
  web_.reset();
  dns_.reset();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  active_ = false;
  Serial.println("portal: closed");
}

}  // namespace bms
```

- [ ] **Step 3: Write `src/hw/MqttPublisher.h` and `src/hw/MqttPublisher.cpp`**

```cpp
// MqttPublisher.h
#pragma once
#include <PubSubClient.h>
#include <WiFi.h>
#include <set>
#include <string>
#include "core/BatteryReading.h"
#include "core/Settings.h"

namespace bms {

class MqttPublisher {
 public:
  MqttPublisher();
  void setDeviceId(const std::string& id) { deviceId_ = id; }
  const std::string& deviceId() const { return deviceId_; }
  bool connect(const MqttSettings& m);  // no-op when connected; false when disabled or unreachable
  bool connected() { return client_.connected(); }
  // Sends discovery the first time per battery and cell count in a session, then the state.
  bool publishBattery(const BatteryEntry& b, const BatteryReading& r, const std::string& isoTime, int expireAfterS);
  void loop() { client_.loop(); }
  void disconnect();

 private:
  WiFiClient net_;
  PubSubClient client_;
  std::string deviceId_;
  std::string host_;  // PubSubClient keeps a pointer to the host string
  std::set<std::string> announced_;
};

}  // namespace bms
```

```cpp
// MqttPublisher.cpp
#include "MqttPublisher.h"
#include "core/MqttPayloads.h"

namespace bms {

MqttPublisher::MqttPublisher() : client_(net_) {
  client_.setBufferSize(1536);
  client_.setKeepAlive(60);
}

bool MqttPublisher::connect(const MqttSettings& m) {
  if (client_.connected()) return true;
  if (!m.enabled || m.host.empty()) return false;
  host_ = m.host;
  client_.setServer(host_.c_str(), m.port);
  const std::string status = mqtt::statusTopic(deviceId_);
  const std::string clientId = "bms-monitor-" + deviceId_;
  const bool ok = client_.connect(clientId.c_str(), m.user.empty() ? nullptr : m.user.c_str(),
                                  m.user.empty() ? nullptr : m.pass.c_str(), status.c_str(), 0, true, "offline");
  if (ok) {
    client_.publish(status.c_str(), "online", true);
    announced_.clear();
  }
  Serial.printf("mqtt %s:%u %s\n", host_.c_str(), m.port, ok ? "connected" : "FAILED");
  return ok;
}

bool MqttPublisher::publishBattery(const BatteryEntry& b, const BatteryReading& r, const std::string& isoTime,
                                   int expireAfterS) {
  if (!client_.connected()) return false;
  const std::string key = b.mac + "/" + std::to_string(r.cell_count);
  if (!announced_.count(key)) {
    for (const auto& msg : mqtt::discovery(deviceId_, b.name, b.mac, r.cell_count, expireAfterS))
      client_.publish(msg.topic.c_str(), msg.payload.c_str(), true);
    announced_.insert(key);
  }
  const std::string state = mqtt::stateJson(r, isoTime);
  return client_.publish(mqtt::stateTopic(deviceId_, b.mac).c_str(), state.c_str(), true);
}

void MqttPublisher::disconnect() {
  if (!client_.connected()) return;
  client_.publish(mqtt::statusTopic(deviceId_).c_str(), "offline", true);
  client_.disconnect();
}

}  // namespace bms
```

- [ ] **Step 4: Add console commands to `src/main.cpp`**

Add includes:

```cpp
#include <esp_mac.h>
#include "hw/MqttPublisher.h"
#include "hw/Portal.h"
#include "hw/WifiManager.h"
```

Add globals:

```cpp
static WifiManager g_wifi;
static Portal g_portal;
static MqttPublisher g_mqtt;
```

In `setup()`, after `timesync::beginFromRtc(...)`:

```cpp
  uint8_t mac[6] = {};
  esp_efuse_mac_get_default(mac);
  char id[8];
  snprintf(id, sizeof id, "%02x%02x%02x", mac[3], mac[4], mac[5]);
  g_mqtt.setDeviceId(id);
```

Add commands before the final `Serial.println(...)`:

```cpp
  console::add("wifi", "wifi        - join the strongest saved network", [](const console::Args&) {
    if (g_wifi.connect(g_settings.wifi, 20000)) {
      Serial.printf("wifi %s ip %s\n", g_wifi.ssid().c_str(), g_wifi.ip().c_str());
      timesync::startNtp(g_settings.timezone);
    } else {
      Serial.println("wifi FAILED (no saved network in range)");
    }
  });
  console::add("portal", "portal      - start the setup hotspot", [](const console::Args&) {
    g_portal.start(&g_settings, [] { Serial.printf("portal saved; sd %s\n", g_store.save(g_settings) ? "ok" : "FAILED"); });
  });
  console::add("mqtt", "mqtt        - poll saved batteries and publish", [](const console::Args&) {
    if (!g_mqtt.connect(g_settings.mqtt)) return;
    const std::string iso = timesync::isoNow();
    for (const auto& b : g_settings.batteries) {
      const PollResult r = pollBattery(b);
      if (r.error == PollError::None)
        Serial.printf("%s published %d\n", b.name.c_str(),
                      g_mqtt.publishBattery(b, r.reading, iso, g_settings.interval_min * 180));
    }
  });
```

In `loop()`, before `delay(10);`:

```cpp
  g_portal.loop();
  g_mqtt.loop();
  timesync::loop();
```

- [ ] **Step 5: Flash and test (needs the user)**

Run: `pio run -e core2 -t upload --upload-port $PORT`
Run: `$PY tools/serial_cmd.py $PORT --reset --listen 3 --wait 5 portal`
Expected: `portal: join WiFi 'BMS-Monitor-Setup', open http://192.168.4.1/`.

Ask the user: join `BMS-Monitor-Setup` from a phone, enter their WiFi and MQTT broker in the form, and press Save. Then:
Run: `$PY tools/serial_cmd.py $PORT --listen 8 --wait 25 config wifi time mqtt`
Expected: `portal saved; sd ok`, `config` shows 1 wifi and mqtt on, `wifi <ssid> ip <addr>`, a `clock synced` line within a few seconds, `mqtt <host>:1883 connected`, `ECO1A2B published 1`, `ECO3C4D published 1`.
Ask the user to confirm two new devices, `ECO1A2B` and `ECO3C4D`, under Settings → Devices → MQTT in Home Assistant, with voltage, SOC and cell sensors. If the user has no broker yet, record that and skip the MQTT half; it is re-tested in Task 14.

- [ ] **Step 6: Commit**

```bash
git add src/hw/WifiManager.* src/hw/Portal.* src/hw/MqttPublisher.* src/main.cpp
git commit -m "Add WiFi manager, captive portal and MQTT publisher

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

---

### Task 11: Alert notifier and power manager

**Files:**
- Create: `src/hw/Notifier.h`, `src/hw/Notifier.cpp`, `src/hw/PowerManager.h`, `src/hw/PowerManager.cpp`
- Modify: `src/main.cpp` (add commands)

**Interfaces:**
- Consumes: `DisplaySettings` (Task 3).
- Produces: `void bms::notifyAlert(bool mute)`; `enum class bms::WakeReason {ColdBoot, Timer, Touch}`; `class bms::PowerManager {void begin(); WakeReason wakeReason() const; bool onUsb() const; int batteryPct() const; void noteActivity(); void update(const DisplaySettings&); bool screenOn() const; uint32_t idleMs() const; void sleepFor(uint32_t seconds); void shutdown();}`.

- [ ] **Step 1: Write `src/hw/Notifier.h` and `src/hw/Notifier.cpp`**

```cpp
// Notifier.h
#pragma once
namespace bms {
void notifyAlert(bool mute);  // 300 ms vibration and two beeps; nothing when muted
}
```

```cpp
// Notifier.cpp
#include "Notifier.h"
#include <M5Unified.h>

namespace bms {

void notifyAlert(bool mute) {
  if (mute) return;
  M5.Power.setVibration(200);
  M5.Speaker.tone(2200, 120);
  delay(180);
  M5.Speaker.tone(2200, 120);
  delay(120);
  M5.Power.setVibration(0);
}

}  // namespace bms
```

- [ ] **Step 2: Write `src/hw/PowerManager.h` and `src/hw/PowerManager.cpp`**

```cpp
// PowerManager.h
#pragma once
#include <cstdint>
#include "core/Settings.h"

namespace bms {

enum class WakeReason { ColdBoot, Timer, Touch };

class PowerManager {
 public:
  void begin();  // reads the wake cause
  WakeReason wakeReason() const { return wake_; }
  bool onUsb() const;       // USB voltage present
  int batteryPct() const;   // device battery, -1 when unknown
  void noteActivity();      // a touch or button: restart the idle timer
  void update(const DisplaySettings& d);  // dims, turns off or wakes the screen
  bool screenOn() const { return screen_ != Screen::Off; }
  uint32_t idleMs() const;
  void sleepFor(uint32_t seconds);  // deep sleep; wakes on the timer or a touch
  void shutdown();

 private:
  enum class Screen { On, Dim, Off };
  Screen screen_ = Screen::On;
  int appliedBrightness_ = -1;
  WakeReason wake_ = WakeReason::ColdBoot;
  uint32_t lastActivityMs_ = 0;
};

}  // namespace bms
```

```cpp
// PowerManager.cpp
#include "PowerManager.h"
#include <M5Unified.h>
#include <esp_sleep.h>
#include <algorithm>

namespace bms {

void PowerManager::begin() {
  const uint32_t causes = esp_sleep_get_wakeup_causes();
  if (causes & (1UL << ESP_SLEEP_WAKEUP_TIMER)) wake_ = WakeReason::Timer;
  else if (causes & (1UL << ESP_SLEEP_WAKEUP_EXT0)) wake_ = WakeReason::Touch;
  else wake_ = WakeReason::ColdBoot;
  lastActivityMs_ = millis();
}

bool PowerManager::onUsb() const { return M5.Power.getVBUSVoltage() > 4000; }

int PowerManager::batteryPct() const { return M5.Power.getBatteryLevel(); }

void PowerManager::noteActivity() { lastActivityMs_ = millis(); }

uint32_t PowerManager::idleMs() const { return millis() - lastActivityMs_; }

void PowerManager::update(const DisplaySettings& d) {
  const uint32_t idle = idleMs();
  Screen want = Screen::On;
  if (d.off_after_s > 0 && idle > static_cast<uint32_t>(d.off_after_s) * 1000UL) want = Screen::Off;
  else if (d.dim_after_s > 0 && idle > static_cast<uint32_t>(d.dim_after_s) * 1000UL) want = Screen::Dim;
  const int pct = want == Screen::Dim ? std::max(5, d.brightness_pct / 4) : d.brightness_pct;
  if (want == screen_ && (want == Screen::Off || pct == appliedBrightness_)) return;
  if (want == Screen::Off) {
    M5.Display.setBrightness(0);
    M5.Display.sleep();
  } else {
    if (screen_ == Screen::Off) M5.Display.wakeup();
    M5.Display.setBrightness(static_cast<uint8_t>(pct * 255 / 100));
    appliedBrightness_ = pct;
  }
  screen_ = want;
}

void PowerManager::sleepFor(uint32_t seconds) { M5.Power.deepSleep(static_cast<uint64_t>(seconds) * 1000000ULL, true); }

void PowerManager::shutdown() { M5.Power.powerOff(); }

}  // namespace bms
```

- [ ] **Step 3: Add console commands to `src/main.cpp`**

Add includes:

```cpp
#include "hw/Notifier.h"
#include "hw/PowerManager.h"
```

Add a global `static PowerManager g_power;`. In `setup()`, right after `M5.begin(cfg);`: `g_power.begin(); M5.Speaker.setVolume(160);`.

Add commands:

```cpp
  console::add("buzz", "buzz        - test the alert", [](const console::Args&) { notifyAlert(false); });
  console::add("power", "power       - USB, battery, wake reason", [](const console::Args&) {
    Serial.printf("usb %d (vbus %d mV)  battery %d%%  wake %d  idle %lu ms\n", g_power.onUsb(),
                  M5.Power.getVBUSVoltage(), g_power.batteryPct(), static_cast<int>(g_power.wakeReason()),
                  static_cast<unsigned long>(g_power.idleMs()));
  });
  console::add("sleep", "sleep <s>   - deep sleep; a touch also wakes", [](const console::Args& a) {
    const uint32_t s = a.size() > 1 ? static_cast<uint32_t>(atoi(a[1].c_str())) : 20;
    Serial.printf("sleeping %u s\n", static_cast<unsigned>(s));
    Serial.flush();
    g_power.sleepFor(s);
  });
```

- [ ] **Step 4: Flash and test (needs the user)**

Run: `pio run -e core2 -t upload --upload-port $PORT`
Run: `$PY tools/serial_cmd.py $PORT --reset --listen 3 --wait 3 power buzz`
Expected: `usb 1 (vbus ~5000 mV) battery NN% wake 0`; the user feels a short vibration and hears two beeps.

Run: `$PY tools/serial_cmd.py $PORT --wait 3 "sleep 15"`, wait 20 s, then `$PY tools/serial_cmd.py $PORT --listen 2 --wait 2 power`
Expected: after the wake, `wake 1` (timer).

Run `$PY tools/serial_cmd.py $PORT --wait 2 "sleep 60"`, ask the user to touch the screen within 10 s, then run `$PY tools/serial_cmd.py $PORT --listen 2 --wait 2 power`.
Expected: `wake 2` (touch).

Ask the user to unplug USB, wait 5 s, plug it back in; run `power` while it is unplugged if the port stays connected, otherwise just confirm the device did not reset. Expected: `usb 0` when unplugged (if visible), `usb 1` after.

- [ ] **Step 5: Commit**

```bash
git add src/hw/Notifier.* src/hw/PowerManager.* src/main.cpp
git commit -m "Add alert notifier and power manager with deep sleep

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

---

### Task 12: UI framework, home and detail screens

**Files:**
- Create: `src/ui/Theme.h`, `src/ui/UiTypes.h`, `src/ui/Ui.h`, `src/ui/Ui.cpp`, `src/ui/HomeScreen.cpp`, `src/ui/DetailScreen.cpp`, `src/hw/Screenshot.h`, `src/hw/Screenshot.cpp`, `tools/screenshot.py`
- Modify: `src/main.cpp` (add `ui` and `shot` commands)

**Interfaces:**
- Consumes: `BatteryReading` (1), `Settings`, `BatteryEntry`, `kMaxBatteries` (3), `AlertState`, `alertLabel` (4), `ageText` (5), `FoundDevice` (8).
- Produces: namespace `bms::ui`: `enum class Screen {Home, Detail, Pair, Settings, Alerts}`; `enum class Action {None, Back, OpenDetail, OpenSettings, OpenPair, OpenAlerts, RefreshNow, StartScan, ToggleShowAll, AddFound, RemoveBattery, IntervalDown, IntervalUp, BrightnessDown, BrightnessUp, ToggleMqtt, ToggleMute, StartPortal, LimitDown, LimitUp}`; `struct Hit {int x, y, w, h; Action action; int arg;}`; `struct BatteryView`, `struct StatusView`, `struct Model` (fields below); `class Ui {void begin(); void render(const Model&); Hit hitAt(int x, int y) const; M5Canvas* canvas();}`; `kStatusH=22`, `kTop=24`. `void bms::dumpScreenshot(M5Canvas&)`.

- [ ] **Step 1: Write `src/ui/Theme.h`**

```cpp
#pragma once
#include <cstdint>

namespace bms::ui::theme {
constexpr uint16_t kBg = 0x0000;       // black
constexpr uint16_t kPanel = 0x18E3;    // #1C1C1C
constexpr uint16_t kButton = 0x3186;   // #333333
constexpr uint16_t kText = 0xFFFF;     // white
constexpr uint16_t kMuted = 0x9CF3;    // #9E9E9E
constexpr uint16_t kAccent = 0x3D7F;   // #3DAEF8
constexpr uint16_t kOk = 0x4E8A;       // #4CD053
constexpr uint16_t kWarn = 0xFCC0;     // #FF9900
constexpr uint16_t kAlert = 0xF145;    // #F02828
constexpr uint16_t kStale = 0x6B4D;    // #6B6B6B
constexpr uint16_t kCellMin = 0x45BF;  // #40B4FF
}  // namespace bms::ui::theme
```

- [ ] **Step 2: Write `src/ui/UiTypes.h`**

```cpp
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "core/AlertEngine.h"
#include "core/BatteryReading.h"
#include "core/Settings.h"
#include "hw/BmsScanner.h"

namespace bms::ui {

enum class Screen { Home, Detail, Pair, Settings, Alerts };

enum class Action {
  None, Back, OpenDetail, OpenSettings, OpenPair, OpenAlerts, RefreshNow,
  StartScan, ToggleShowAll, AddFound, RemoveBattery,
  IntervalDown, IntervalUp, BrightnessDown, BrightnessUp, ToggleMqtt, ToggleMute, StartPortal,
  LimitDown, LimitUp
};

struct Hit {
  int x, y, w, h;
  Action action;
  int arg;
};

struct BatteryView {
  BatteryEntry entry;
  bool hasReading = false;
  BatteryReading reading;
  uint32_t ageS = 0;
  bool stale = false;  // the last poll failed
  AlertState alerts;
};

struct StatusView {
  std::string clock = "--:--";
  bool clockValid = false;
  bool wifi = false;
  bool mqttEnabled = false;
  bool mqttConnected = false;
  int deviceBatteryPct = 0;
  bool onUsb = true;
  int nextPollS = 0;
  bool sdOk = true;
  bool portal = false;
  std::string busy;  // "Reading ECO1A2B" while polling
};

struct Model {
  Screen screen = Screen::Home;
  int selected = 0;  // battery index on the Detail screen
  bool confirmRemove = false;
  std::vector<BatteryView> batteries;
  StatusView status;
  const Settings* settings = nullptr;
  std::vector<FoundDevice> found;
  bool scanned = false;
  bool showAll = false;
  std::string ip;
};

}  // namespace bms::ui
```

- [ ] **Step 3: Write `src/ui/Ui.h`**

```cpp
#pragma once
#include <M5GFX.h>
#include <string>
#include <vector>
#include "ui/Theme.h"
#include "ui/UiTypes.h"

namespace bms::ui {

constexpr int kStatusH = 22;
constexpr int kTop = 24;  // content starts below the status bar

std::string fmt(const char* format, ...);
uint16_t socColor(int soc, bool stale);

// Draws a Model into an off-screen canvas, pushes it, and remembers the touch areas.
class Ui {
 public:
  void begin();
  void render(const Model& m);
  Hit hitAt(int x, int y) const;
  M5Canvas* canvas() { return canvas_; }

 private:
  M5Canvas* canvas_ = nullptr;
  std::vector<Hit> hits_;

  void addHit(int x, int y, int w, int h, Action a, int arg = 0);
  void button(int x, int y, int w, int h, const char* label, Action a, int arg = 0, uint16_t color = theme::kButton);
  void stepperRow(int y, const char* label, const std::string& value, Action down, Action up, int arg = 0);
  void toggleRow(int y, const char* label, bool on, Action a);
  void flowArrow(int x, int yMid, float amps);
  void drawStatus(const StatusView& s);
  void drawHome(const Model& m);
  void drawCard(int x, int y, int w, int h, const BatteryView& b, int index);
  void drawDetail(const Model& m);
  void drawCellBars(int x, int y, int w, int h, const BatteryReading& r);
  void drawPair(const Model& m);
  void drawSettings(const Model& m);
  void drawAlerts(const Model& m);
};

}  // namespace bms::ui
```

- [ ] **Step 4: Write `src/ui/Ui.cpp`** (core, widgets, status bar; screens are stubs until their files exist)

```cpp
#include "ui/Ui.h"
#include <M5Unified.h>
#include <cstdarg>
#include <cstdio>

namespace bms::ui {

std::string fmt(const char* format, ...) {
  char buf[96];
  va_list ap;
  va_start(ap, format);
  vsnprintf(buf, sizeof buf, format, ap);
  va_end(ap);
  return buf;
}

uint16_t socColor(int soc, bool stale) {
  if (stale) return theme::kStale;
  if (soc < 20) return theme::kAlert;
  if (soc < 50) return theme::kWarn;
  return theme::kOk;
}

void Ui::begin() {
  canvas_ = new M5Canvas(&M5.Display);
  canvas_->setPsram(true);
  canvas_->setColorDepth(16);
  canvas_->createSprite(M5.Display.width(), M5.Display.height());
}

void Ui::render(const Model& m) {
  hits_.clear();
  M5Canvas& c = *canvas_;
  c.fillScreen(theme::kBg);
  drawStatus(m.status);
  switch (m.screen) {
    case Screen::Home: drawHome(m); break;
    case Screen::Detail: drawDetail(m); break;
    case Screen::Pair: drawPair(m); break;
    case Screen::Settings: drawSettings(m); break;
    case Screen::Alerts: drawAlerts(m); break;
  }
  if (m.status.portal) {
    c.fillRect(0, c.height() - 20, c.width(), 20, theme::kAccent);
    c.setFont(&fonts::Font2);
    c.setTextColor(theme::kBg);
    c.setTextDatum(middle_center);
    c.drawString("Setup: join WiFi BMS-Monitor-Setup", c.width() / 2, c.height() - 10);
  }
  c.pushSprite(0, 0);
}

Hit Ui::hitAt(int x, int y) const {
  for (auto it = hits_.rbegin(); it != hits_.rend(); ++it)
    if (x >= it->x && x < it->x + it->w && y >= it->y && y < it->y + it->h) return *it;
  return {0, 0, 0, 0, Action::None, 0};
}

void Ui::addHit(int x, int y, int w, int h, Action a, int arg) { hits_.push_back({x, y, w, h, a, arg}); }

void Ui::button(int x, int y, int w, int h, const char* label, Action a, int arg, uint16_t color) {
  M5Canvas& c = *canvas_;
  c.fillRoundRect(x, y, w, h, 6, color);
  c.setFont(&fonts::FreeSansBold9pt7b);
  c.setTextColor(theme::kText);
  c.setTextDatum(middle_center);
  c.drawString(label, x + w / 2, y + h / 2);
  addHit(x, y, w, h, a, arg);
}

void Ui::stepperRow(int y, const char* label, const std::string& value, Action down, Action up, int arg) {
  M5Canvas& c = *canvas_;
  c.setFont(&fonts::FreeSans9pt7b);
  c.setTextColor(theme::kText);
  c.setTextDatum(middle_left);
  c.drawString(label, 8, y + 15);
  c.setFont(&fonts::FreeSansBold9pt7b);
  c.setTextDatum(middle_center);
  c.drawString(value.c_str(), 160, y + 15);
  button(208, y, 50, 30, "-", down, arg);
  button(264, y, 50, 30, "+", up, arg);
}

void Ui::toggleRow(int y, const char* label, bool on, Action a) {
  M5Canvas& c = *canvas_;
  c.setFont(&fonts::FreeSans9pt7b);
  c.setTextColor(theme::kText);
  c.setTextDatum(middle_left);
  c.drawString(label, 8, y + 15);
  button(208, y, 106, 30, on ? "On" : "Off", a, 0, on ? theme::kOk : theme::kButton);
}

void Ui::flowArrow(int x, int yMid, float amps) {
  M5Canvas& c = *canvas_;
  if (amps > 0.05f) c.fillTriangle(x, yMid + 5, x + 10, yMid + 5, x + 5, yMid - 5, theme::kOk);       // charging
  else if (amps < -0.05f) c.fillTriangle(x, yMid - 5, x + 10, yMid - 5, x + 5, yMid + 5, theme::kWarn);  // discharging
}

void Ui::drawStatus(const StatusView& s) {
  M5Canvas& c = *canvas_;
  const int mid = kStatusH / 2;
  c.fillRect(0, 0, c.width(), kStatusH, theme::kPanel);
  c.setFont(&fonts::FreeSansBold9pt7b);
  c.setTextDatum(middle_left);
  c.setTextColor(s.clockValid ? theme::kText : theme::kWarn);
  c.drawString(s.clock.c_str(), 4, mid);
  c.setFont(&fonts::Font2);
  c.setTextColor(s.portal ? theme::kAccent : (s.wifi ? theme::kOk : theme::kMuted));
  c.drawString(s.portal ? "SETUP" : "WiFi", 58, mid);
  if (s.mqttEnabled) {
    c.setTextColor(s.mqttConnected ? theme::kOk : theme::kAlert);
    c.drawString("MQTT", 104, mid);
  }
  if (!s.sdOk) {
    c.setTextColor(theme::kAlert);
    c.drawString("NO SD", 148, mid);
  }
  c.setTextDatum(middle_right);
  if (!s.busy.empty()) {
    c.setTextColor(theme::kAccent);
    c.drawString((s.busy + "...").c_str(), c.width() - 4, mid);
    return;
  }
  c.setTextColor(theme::kText);
  const std::string right = fmt("%s%d%%  next %d:%02d", s.onUsb ? "USB " : "", s.deviceBatteryPct, s.nextPollS / 60,
                                s.nextPollS % 60);
  c.drawString(right.c_str(), c.width() - 4, mid);
}

}  // namespace bms::ui
```

- [ ] **Step 5: Write `src/ui/HomeScreen.cpp`**

```cpp
#include <M5Unified.h>
#include "core/TextFormat.h"
#include "ui/Ui.h"

namespace bms::ui {

void Ui::drawHome(const Model& m) {
  M5Canvas& c = *canvas_;
  const int n = static_cast<int>(m.batteries.size());
  const int W = c.width();
  const int H = c.height() - kTop;
  if (n == 0) {
    c.setFont(&fonts::FreeSans9pt7b);
    c.setTextColor(theme::kMuted);
    c.setTextDatum(middle_center);
    c.drawString("No batteries paired yet.", W / 2, kTop + 60);
    button(60, kTop + 100, 200, 50, "Pair a battery", Action::OpenPair);
    return;
  }
  const int gap = 4;
  for (int i = 0; i < n; i++) {
    int x, y, w, h;
    if (n == 1) {
      x = gap; y = kTop; w = W - 2 * gap; h = H - gap;
    } else if (n == 2) {
      x = gap; w = W - 2 * gap; h = (H - 2 * gap) / 2; y = kTop + i * (h + gap);
    } else {
      w = (W - 3 * gap) / 2; h = (H - 2 * gap) / 2;
      x = gap + (i % 2) * (w + gap); y = kTop + (i / 2) * (h + gap);
    }
    drawCard(x, y, w, h, m.batteries[i], i);
  }
}

void Ui::drawCard(int x, int y, int w, int h, const BatteryView& b, int index) {
  M5Canvas& c = *canvas_;
  const bool alert = b.alerts.any();
  const bool big = h > 150;
  const bool wide = w > 200;
  const uint16_t border = alert ? theme::kAlert : (b.stale ? theme::kStale : theme::kPanel);
  c.fillRoundRect(x, y, w, h, 8, theme::kPanel);
  c.drawRoundRect(x, y, w, h, 8, border);
  if (alert) c.drawRoundRect(x + 1, y + 1, w - 2, h - 2, 7, border);
  addHit(x, y, w, h, Action::OpenDetail, index);

  c.setTextDatum(top_left);
  c.setFont(&fonts::FreeSansBold9pt7b);
  c.setTextColor(theme::kText);
  c.drawString(b.entry.name.c_str(), x + 8, y + 6);
  if (!b.hasReading) {
    c.setFont(&fonts::FreeSans9pt7b);
    c.setTextColor(theme::kMuted);
    c.drawString(b.stale ? "No reply" : "Waiting for first reading", x + 8, y + 32);
    return;
  }

  const BatteryReading& r = b.reading;
  const uint16_t socCol = socColor(r.soc_pct, b.stale);
  c.setTextDatum(top_right);
  c.setFont(big ? &fonts::FreeSansBold24pt7b : &fonts::FreeSansBold12pt7b);
  c.setTextColor(socCol);
  c.drawString(fmt("%u%%", r.soc_pct).c_str(), x + w - 8, y + 4);

  const int barY = y + (big ? 58 : 30);
  const int barW = w - 16;
  c.fillRoundRect(x + 8, barY, barW, 8, 3, theme::kBg);
  c.fillRoundRect(x + 8, barY, barW * r.soc_pct / 100, 8, 3, socCol);

  c.setTextDatum(top_left);
  c.setFont(big ? &fonts::FreeSansBold12pt7b : &fonts::FreeSans9pt7b);
  c.setTextColor(b.stale ? theme::kMuted : theme::kText);
  const int lineH = big ? 30 : 20;
  int ty = barY + 14;
  if (wide) {
    const std::string line = fmt("%.2f V   %.2f A   %.0f W", r.voltage_v, r.current_a, r.power_w);
    c.drawString(line.c_str(), x + 8, ty);
    flowArrow(x + 16 + c.textWidth(line.c_str()), ty + lineH / 2 - 2, r.current_a);
    ty += lineH;
  } else {
    c.drawString(fmt("%.2f V", r.voltage_v).c_str(), x + 8, ty);
    ty += lineH;
    const std::string line = fmt("%.1f A  %.0f W", r.current_a, r.power_w);
    c.drawString(line.c_str(), x + 8, ty);
    flowArrow(x + 14 + c.textWidth(line.c_str()), ty + lineH / 2 - 2, r.current_a);
    ty += lineH;
  }
  if (big && r.cell_count) {
    c.setFont(&fonts::FreeSans9pt7b);
    c.setTextColor(theme::kMuted);
    c.drawString(fmt("Cells %.3f-%.3f V (%u mV)   %d C", r.cellMinMv() / 1000.0f, r.cellMaxMv() / 1000.0f,
                     r.cellSpreadMv(), r.maxTempC())
                     .c_str(),
                 x + 8, ty);
  }

  c.setFont(&fonts::Font2);
  if (alert) {
    c.setTextDatum(bottom_left);
    c.setTextColor(theme::kAlert);
    c.drawString(alertLabel(b.alerts.firstActive()), x + 8, y + h - 6);
  }
  c.setTextDatum(bottom_right);
  c.setTextColor(theme::kMuted);
  c.drawString(ageText(b.ageS).c_str(), x + w - 8, y + h - 6);
}

}  // namespace bms::ui
```

- [ ] **Step 6: Write `src/ui/DetailScreen.cpp`**

```cpp
#include <M5Unified.h>
#include <algorithm>
#include "core/TextFormat.h"
#include "ui/Ui.h"

namespace bms::ui {

void Ui::drawDetail(const Model& m) {
  M5Canvas& c = *canvas_;
  if (m.selected < 0 || m.selected >= static_cast<int>(m.batteries.size())) return;
  const BatteryView& b = m.batteries[m.selected];
  const BatteryReading& r = b.reading;

  c.setTextDatum(top_left);
  c.setFont(&fonts::FreeSansBold9pt7b);
  c.setTextColor(theme::kText);
  c.drawString(b.entry.name.c_str(), 6, kTop + 2);
  c.setFont(&fonts::Font2);
  c.setTextColor(theme::kMuted);
  c.drawString(b.entry.mac.c_str(), 6, kTop + 22);
  c.setTextDatum(top_right);
  c.drawString(b.hasReading ? ageText(b.ageS).c_str() : "no reading", c.width() - 6, kTop + 4);

  if (b.hasReading) {
    struct Row {
      const char* label;
      std::string value;
    };
    const Row rows[] = {
        {"Voltage", fmt("%.3f V", r.voltage_v)},
        {"Current", fmt("%.2f A", r.current_a)},
        {"Power", fmt("%.1f W", r.power_w)},
        {"SOC/SOH", fmt("%u%% / %u%%", r.soc_pct, r.soh_pct)},
        {"Capacity", fmt("%.2f / %.2f Ah", r.remaining_ah, r.full_ah)},
        {"Cycles", fmt("%u", r.cycles)},
        {"Temps", fmt("%d %d %d %d C", r.temps_c[0], r.temps_c[1], r.temps_c[2], r.temps_c[3])},
        {"Amb/MOS", fmt("%d / %d C", r.temps_c[4], r.temps_c[5])},
    };
    int y = kTop + 42;
    c.setFont(&fonts::Font2);
    for (const Row& row : rows) {
      c.setTextDatum(top_left);
      c.setTextColor(theme::kMuted);
      c.drawString(row.label, 6, y);
      c.setTextColor(b.stale ? theme::kMuted : theme::kText);
      c.drawString(row.value.c_str(), 74, y);
      y += 17;
    }
    drawCellBars(176, kTop + 42, 138, 96, r);
  }

  if (b.alerts.any()) {
    std::string labels;
    for (size_t k = 0; k < kAlertKinds; k++)
      if (b.alerts.active[k]) labels += std::string(labels.empty() ? "" : ", ") + alertLabel(static_cast<AlertKind>(k));
    c.setFont(&fonts::Font2);
    c.setTextDatum(top_left);
    c.setTextColor(theme::kAlert);
    c.drawString(labels.c_str(), 6, c.height() - 34);
  }
  button(176, c.height() - 36, 138, 32, m.confirmRemove ? "Tap to confirm" : "Remove", Action::RemoveBattery,
         m.selected, m.confirmRemove ? theme::kAlert : theme::kButton);
}

void Ui::drawCellBars(int x, int y, int w, int h, const BatteryReading& r) {
  M5Canvas& c = *canvas_;
  if (r.cell_count == 0) return;
  const int n = r.cell_count;
  const int gap = n > 8 ? 1 : 3;
  const int bw = std::max(2, (w - gap * (n - 1)) / n);
  const int mn = r.cellMinMv();
  const int mx = r.cellMaxMv();
  constexpr int lo = 2500, hi = 3700;  // LiFePO4 range shown
  for (int i = 0; i < n; i++) {
    const int mv = r.cells_mv[i];
    const int bh = std::max(2, std::min(h, (mv - lo) * h / (hi - lo)));
    uint16_t col = theme::kOk;
    if (mx != mn && mv == mx) col = theme::kWarn;
    if (mx != mn && mv == mn) col = theme::kCellMin;
    c.fillRect(x + i * (bw + gap), y + h - bh, bw, bh, col);
  }
  c.setFont(&fonts::Font2);
  c.setTextColor(theme::kMuted);
  c.setTextDatum(top_left);
  c.drawString(fmt("%.3f-%.3f V", mn / 1000.0f, mx / 1000.0f).c_str(), x, y + h + 4);
  c.drawString(fmt("spread %d mV", mx - mn).c_str(), x, y + h + 20);
}

}  // namespace bms::ui
```

- [ ] **Step 7: Add temporary stubs so the project links** — `src/ui/PairScreen.cpp` and `src/ui/SettingsScreen.cpp` (Task 13 replaces both)

```cpp
// PairScreen.cpp (stub, replaced in Task 13)
#include "ui/Ui.h"
namespace bms::ui {
void Ui::drawPair(const Model&) {}
}
```

```cpp
// SettingsScreen.cpp (stub, replaced in Task 13)
#include "ui/Ui.h"
namespace bms::ui {
void Ui::drawSettings(const Model&) {}
void Ui::drawAlerts(const Model&) {}
}
```

- [ ] **Step 8: Write `src/hw/Screenshot.h` and `src/hw/Screenshot.cpp`**

```cpp
// Screenshot.h
#pragma once
#include <M5GFX.h>
namespace bms {
// Prints "SHOT BEGIN w h", one line of RGB565 hex per row, then "SHOT END" (tools/screenshot.py).
void dumpScreenshot(M5Canvas& canvas);
}
```

```cpp
// Screenshot.cpp
#include "Screenshot.h"
#include <Arduino.h>
#include <string>

namespace bms {

void dumpScreenshot(M5Canvas& c) {
  Serial.printf("SHOT BEGIN %d %d\n", static_cast<int>(c.width()), static_cast<int>(c.height()));
  std::string line;
  char hex[5];
  for (int y = 0; y < c.height(); y++) {
    line.clear();
    for (int x = 0; x < c.width(); x++) {
      snprintf(hex, sizeof hex, "%04x", c.readPixel(x, y));
      line += hex;
    }
    Serial.println(line.c_str());
  }
  Serial.println("SHOT END");
}

}  // namespace bms
```

- [ ] **Step 9: Write `tools/screenshot.py`**

```python
"""Save the Core2 screen as a PNG: screenshot.py PORT OUT.png

Sends the console command "shot" and decodes the RGB565 rows it prints.
Run with /opt/homebrew/opt/platformio/libexec/bin/python (it has pyserial).
"""
import struct
import sys
import time
import zlib

import serial


def write_png(path, w, h, rows):
    raw = b"".join(b"\x00" + r for r in rows)

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)))
        f.write(chunk(b"IDAT", zlib.compress(raw, 9)))
        f.write(chunk(b"IEND", b""))


port, out = sys.argv[1], sys.argv[2]
s = serial.Serial()
s.port, s.baudrate, s.timeout = port, 115200, 1
s.dtr = False
s.rts = False
s.open()
s.reset_input_buffer()
s.write(b"shot\n")
w = h = None
rows = []
deadline = time.time() + 120
while time.time() < deadline:
    line = s.readline().decode("ascii", "replace").strip()
    if line.startswith("SHOT BEGIN"):
        _, _, w, h = line.split()
        w, h, rows = int(w), int(h), []
    elif line == "SHOT END":
        break
    elif w and len(line) == w * 4:
        px = bytearray()
        for i in range(0, len(line), 4):
            v = int(line[i : i + 4], 16)
            px += bytes([((v >> 11) & 0x1F) * 255 // 31, ((v >> 5) & 0x3F) * 255 // 63, (v & 0x1F) * 255 // 31])
        rows.append(bytes(px))
s.close()
if not w or len(rows) != h:
    sys.exit(f"incomplete screenshot: {len(rows)} of {h} rows")
write_png(out, w, h, rows)
print(f"saved {out}")
```

- [ ] **Step 10: Add the `ui` demo and `shot` commands to `src/main.cpp`**

Add includes `#include "hw/Screenshot.h"` and `#include "ui/Ui.h"`, and globals `static ui::Ui g_ui; static ui::Model g_model;`. In `setup()` after `M5.begin(cfg);` add `g_ui.begin();`.

Add commands:

```cpp
  console::add("ui", "ui <screen> [n] - demo: home|detail|pair|settings|alerts, n batteries", [](const console::Args& a) {
    const std::string screen = a.size() > 1 ? a[1] : "home";
    const int n = a.size() > 2 ? atoi(a[2].c_str()) : 2;
    g_model = ui::Model();
    g_model.settings = &g_settings;
    g_model.status.clock = "17:05";
    g_model.status.clockValid = true;
    g_model.status.wifi = true;
    g_model.status.mqttEnabled = true;
    g_model.status.mqttConnected = true;
    g_model.status.deviceBatteryPct = 87;
    g_model.status.nextPollS = 254;
    const char* names[] = {"ECO1A2B", "ECO3C4D", "ECO0001", "ECO0002"};
    for (int i = 0; i < n && i < 4; i++) {
      ui::BatteryView v;
      v.entry = {names[i], "c0:ff:ee:01:1a:2" + std::to_string(i), 0};
      v.hasReading = i != 3;
      v.reading.voltage_v = 13.35f - i * 0.4f;
      v.reading.current_a = i == 0 ? -2.4f : (i == 1 ? 3.1f : 0.0f);
      v.reading.power_w = v.reading.voltage_v * v.reading.current_a;
      v.reading.soc_pct = static_cast<uint8_t>(99 - i * 35);
      v.reading.soh_pct = 100;
      v.reading.remaining_ah = 19.9f - i * 7;
      v.reading.full_ah = 20.0f;
      v.reading.temps_c = {21, 26, 26, 26, 22, 26};
      v.reading.cell_count = 4;
      const uint16_t cells[] = {3332, 3345, 3343, static_cast<uint16_t>(3331 - i * 60)};
      for (int k = 0; k < 4; k++) v.reading.cells_mv[k] = cells[k];
      v.ageS = 40 + i * 100;
      v.stale = i == 3;
      if (i == 2) v.alerts.active[static_cast<size_t>(AlertKind::SocLow)] = true;
      g_model.batteries.push_back(v);
    }
    if (screen == "detail") g_model.screen = ui::Screen::Detail;
    if (screen == "pair") {
      g_model.screen = ui::Screen::Pair;
      g_model.scanned = true;
      g_model.found = {{"ECO1A2B", "c0:ff:ee:01:1a:20", 0, -71, true}, {"ECO9999", "aa:bb:cc:dd:ee:ff", 0, -84, true}};
    }
    if (screen == "settings") g_model.screen = ui::Screen::Settings;
    if (screen == "alerts") g_model.screen = ui::Screen::Alerts;
    g_ui.render(g_model);
    Serial.printf("rendered %s with %d batteries\n", screen.c_str(), n);
  });
  console::add("shot", "shot        - dump the screen (tools/screenshot.py)", [](const console::Args&) {
    dumpScreenshot(*g_ui.canvas());
  });
```

- [ ] **Step 11: Flash and check the screens with screenshots**

Run: `pio run -e core2 -t upload --upload-port $PORT`
For each of `"ui home 1"`, `"ui home 2"`, `"ui home 4"`, `"ui home 0"`, `"ui detail 2"`:
Run: `$PY tools/serial_cmd.py $PORT --wait 2 "<cmd>"` then `$PY tools/screenshot.py $PORT $SHOTS/<name>.png` (name it after the command, e.g. `home-4.png`), and open the PNG.
Expected: status bar reads `17:05  WiFi  MQTT … USB 87%  next 4:14`; cards fit without overlapping text; 4-battery grid shows the red SOC-low card and the grey stale card; the detail screen shows 8 rows, 4 cell bars (lowest blue, highest orange) and a Remove button; text never runs off a card. Fix any overlap before committing. If colours look swapped, `readPixel` returns byte-swapped RGB565: swap the bytes in `screenshot.py`.

- [ ] **Step 12: Commit**

```bash
git add src/ui src/hw/Screenshot.* tools/screenshot.py src/main.cpp
git commit -m "Add UI framework with home and detail screens, screenshot tool

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

---

### Task 13: Pair, settings and alert-limit screens

**Files:**
- Modify: `src/ui/PairScreen.cpp`, `src/ui/SettingsScreen.cpp` (replace the stubs)

**Interfaces:**
- Consumes: `Ui` helpers and `Model` (Task 12), `Settings`, `kMaxBatteries` (Task 3).
- Produces: `Ui::drawPair`, `Ui::drawSettings`, `Ui::drawAlerts`. Alert rows use `Action::LimitDown/LimitUp` with `arg` 0..5 = SOC low, cell low, cell high, spread, temp high, missed polls (Task 14's `adjustLimit` uses the same order).

- [ ] **Step 1: Replace `src/ui/PairScreen.cpp`**

```cpp
#include <M5Unified.h>
#include "ui/Ui.h"

namespace bms::ui {

void Ui::drawPair(const Model& m) {
  M5Canvas& c = *canvas_;
  const int W = c.width();
  const int paired = m.settings ? static_cast<int>(m.settings->batteries.size()) : 0;
  button(4, kTop + 2, 100, 30, "Scan", Action::StartScan);
  button(110, kTop + 2, 100, 30, m.showAll ? "ECO only" : "Show all", Action::ToggleShowAll);
  c.setFont(&fonts::Font2);
  c.setTextColor(theme::kMuted);
  c.setTextDatum(middle_right);
  c.drawString(fmt("%d/%d paired", paired, kMaxBatteries).c_str(), W - 6, kTop + 17);

  int y = kTop + 38;
  c.setTextDatum(top_left);
  if (!m.scanned) {
    c.setFont(&fonts::FreeSans9pt7b);
    c.drawString("Tap Scan to look for batteries nearby.", 8, y + 10);
    return;
  }
  if (m.found.empty()) {
    c.setFont(&fonts::FreeSans9pt7b);
    c.drawString("Nothing found. Is the battery in range?", 8, y + 10);
    return;
  }
  const bool full = paired >= kMaxBatteries;
  const int rowH = 30;
  for (size_t i = 0; i < m.found.size() && y + rowH <= c.height(); i++) {
    const FoundDevice& f = m.found[i];
    const bool saved = m.settings && m.settings->findBattery(f.mac) >= 0;
    const int mid = y + (rowH - 3) / 2;
    c.fillRoundRect(4, y, W - 8, rowH - 3, 5, theme::kPanel);
    c.setTextDatum(middle_left);
    c.setFont(&fonts::FreeSansBold9pt7b);
    c.setTextColor(f.eco ? theme::kText : theme::kMuted);
    c.drawString(f.name.empty() ? "(no name)" : f.name.c_str(), 10, mid);
    c.setFont(&fonts::Font2);
    c.setTextColor(theme::kMuted);
    c.drawString(f.mac.c_str(), 112, mid);
    c.setTextDatum(middle_right);
    c.setTextColor(saved ? theme::kOk : theme::kText);
    c.drawString(saved ? "saved" : fmt("%d dBm", f.rssi).c_str(), W - 10, mid);
    if (!saved && !full) addHit(4, y, W - 8, rowH - 3, Action::AddFound, static_cast<int>(i));
    y += rowH;
  }
}

}  // namespace bms::ui
```

- [ ] **Step 2: Replace `src/ui/SettingsScreen.cpp`**

```cpp
#include <M5Unified.h>
#include "ui/Ui.h"

namespace bms::ui {

void Ui::drawSettings(const Model& m) {
  M5Canvas& c = *canvas_;
  if (!m.settings) return;
  const Settings& s = *m.settings;
  int y = kTop + 4;
  stepperRow(y, "Interval", fmt("%d min", s.interval_min), Action::IntervalDown, Action::IntervalUp);
  y += 34;
  stepperRow(y, "Brightness", fmt("%d%%", s.display.brightness_pct), Action::BrightnessDown, Action::BrightnessUp);
  y += 34;
  toggleRow(y, "MQTT", s.mqtt.enabled, Action::ToggleMqtt);
  y += 34;
  toggleRow(y, "Alert sound", !s.mute, Action::ToggleMute);
  y += 34;
  button(4, y, 100, 32, "Pair", Action::OpenPair);
  button(110, y, 100, 32, "Alerts", Action::OpenAlerts);
  button(216, y, 100, 32, "Network", Action::StartPortal);
  y += 38;
  c.setFont(&fonts::Font2);
  c.setTextColor(theme::kMuted);
  c.setTextDatum(top_left);
  c.drawString(fmt("v%s   %s", FW_VERSION, m.ip.empty() ? "offline" : m.ip.c_str()).c_str(), 8, y);
}

void Ui::drawAlerts(const Model& m) {
  if (!m.settings) return;
  const AlertLimits& l = m.settings->alerts;
  int y = kTop + 2;
  stepperRow(y, "SOC low", fmt("< %d %%", l.soc_low_pct), Action::LimitDown, Action::LimitUp, 0);
  y += 34;
  stepperRow(y, "Cell low", fmt("< %.2f V", l.cell_low_v), Action::LimitDown, Action::LimitUp, 1);
  y += 34;
  stepperRow(y, "Cell high", fmt("> %.2f V", l.cell_high_v), Action::LimitDown, Action::LimitUp, 2);
  y += 34;
  stepperRow(y, "Spread", fmt("> %d mV", l.cell_spread_mv), Action::LimitDown, Action::LimitUp, 3);
  y += 34;
  stepperRow(y, "Temp high", fmt("> %d C", l.temp_high_c), Action::LimitDown, Action::LimitUp, 4);
  y += 34;
  stepperRow(y, "No reply", fmt("%d polls", l.missed_polls), Action::LimitDown, Action::LimitUp, 5);
}

}  // namespace bms::ui
```

- [ ] **Step 3: Flash and check with screenshots**

Run: `pio run -e core2 -t upload --upload-port $PORT`
For each of `"ui pair 2"`, `"ui settings 2"`, `"ui alerts 2"`: run it with `$PY tools/serial_cmd.py $PORT --wait 2 "<cmd>"`, then `$PY tools/screenshot.py $PORT $SHOTS/<name>.png`, and open the PNG.
Expected: pair list shows two rows with names, MACs and RSSI (the paired battery reads `saved`, when it matches the settings); settings shows 4 rows plus the Pair/Alerts/Network buttons and the version line; alerts shows 6 stepper rows that fit above the bottom edge. Fix any overlap before committing.

- [ ] **Step 4: Commit**

```bash
git add src/ui/PairScreen.cpp src/ui/SettingsScreen.cpp
git commit -m "Add pair, settings and alert-limit screens

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

---

### Task 14: App — poll loop, actions, power and retained state

**Files:**
- Create: `src/App.h`, `src/App.cpp`, `src/AppUi.cpp`
- Modify: `src/main.cpp` (replace the bring-up console with the App)

**Interfaces:**
- Consumes: everything above.
- Produces: `class bms::App {void setup(); void loop();}`. Console commands in the final firmware: `status`, `poll`, `shot`, `portal`, `buzz`, `reboot`.

- [ ] **Step 1: Write `src/App.h`**

```cpp
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include "core/AlertEngine.h"
#include "core/BatteryReading.h"
#include "core/Settings.h"
#include "hw/MqttPublisher.h"
#include "hw/Portal.h"
#include "hw/PowerManager.h"
#include "hw/SettingsStore.h"
#include "hw/WifiManager.h"
#include "ui/Ui.h"

namespace bms {

struct BatteryState {
  bool hasReading = false;
  bool stale = false;
  int64_t readingEpoch = 0;
  BatteryReading reading;
  AlertState alerts;
};

class App {
 public:
  void setup();
  void loop();

 private:
  SettingsStore store_;
  Settings settings_;
  PowerManager power_;
  WifiManager wifi_;
  Portal portal_;
  MqttPublisher mqtt_;
  ui::Ui ui_;
  ui::Model model_;
  std::map<std::string, BatteryState> states_;  // by MAC
  int64_t nextPollEpoch_ = 0;
  bool pollRequested_ = false;
  bool dirty_ = true;
  bool csvOk_ = true;
  bool ntpStarted_ = false;
  bool portalWasActive_ = false;
  uint32_t lastRenderMs_ = 0;
  uint32_t ignoreTouchUntilMs_ = 0;

  // App.cpp
  void pollAll();
  void publishAll(const std::string& iso);
  void checkPower();
  void connectNetwork(uint32_t timeoutMs);
  void startPortal();
  void saveSettings();
  void syncStates();
  void saveRetained();
  void restoreRetained();
  void registerCommands();
  // AppUi.cpp
  void handleInput();
  void handleAction(ui::Action action, int arg);
  void back();
  void adjustLimit(int index, int dir);
  void render();
  void updateModel();
};

}  // namespace bms
```

- [ ] **Step 2: Write `src/App.cpp`**

```cpp
#include "App.h"
#include <M5Unified.h>
#include <NimBLEDevice.h>
#include <esp_attr.h>
#include <esp_mac.h>
#include <cstring>
#include "core/CsvFormat.h"
#include "hw/BmsClient.h"
#include "hw/Console.h"
#include "hw/CsvLogger.h"
#include "hw/Notifier.h"
#include "hw/Screenshot.h"
#include "hw/TimeSync.h"

namespace bms {
namespace {

constexpr uint32_t kMagic = 0xB35A0001;
constexpr uint32_t kIdleBeforeSleepMs = 30000;
constexpr int kLowBatteryPct = 10;

struct RetainedBattery {
  char mac[18];
  BatteryState state;
};

struct Retained {
  uint32_t magic;
  int64_t nextPollEpoch;
  RetainedBattery bats[kMaxBatteries];
};

// Survives deep sleep. RTC_NOINIT: never initialised at boot, so kMagic says whether it is valid.
RTC_NOINIT_ATTR Retained g_retained;

std::string makeDeviceId() {
  uint8_t mac[6] = {};
  esp_efuse_mac_get_default(mac);
  char buf[8];
  snprintf(buf, sizeof buf, "%02x%02x%02x", mac[3], mac[4], mac[5]);
  return buf;
}

}  // namespace

void App::setup() {
  auto cfg = M5.config();
  M5.begin(cfg);
  M5.Speaker.setVolume(160);
  power_.begin();
  store_.begin();
  settings_ = store_.load();
  timesync::beginFromRtc(settings_.timezone);
  mqtt_.setDeviceId(makeDeviceId());
  ui_.begin();
  NimBLEDevice::init("BMS-Monitor");
  syncStates();
  registerCommands();

  const WakeReason wake = power_.wakeReason();
  const int64_t now = time(nullptr);
  if (wake != WakeReason::ColdBoot && g_retained.magic == kMagic) {
    restoreRetained();
    nextPollEpoch_ = wake == WakeReason::Touch ? g_retained.nextPollEpoch : now;
  } else {
    g_retained.magic = 0;
    nextPollEpoch_ = now;
  }
  Serial.printf("BMS Monitor %s, wake %d, %u batteries, device %s\n", FW_VERSION, static_cast<int>(wake),
                static_cast<unsigned>(settings_.batteries.size()), mqtt_.deviceId().c_str());

  if (wake == WakeReason::ColdBoot) {
    model_.status.busy = "Joining WiFi";
    render();
    connectNetwork(20000);
    if (!wifi_.connected()) startPortal();  // no saved network, or none reachable
    model_.status.busy.clear();
  }
  dirty_ = true;
}

void App::loop() {
  M5.update();
  console::loop();
  handleInput();
  portal_.loop();
  if (portalWasActive_ && !portal_.active()) {
    connectNetwork(20000);
    dirty_ = true;
  }
  portalWasActive_ = portal_.active();
  timesync::loop();
  mqtt_.loop();
  power_.update(settings_.display);

  const int64_t now = time(nullptr);
  const int64_t period = settings_.interval_min * 60LL;
  if (nextPollEpoch_ - now > period) nextPollEpoch_ = now + period;  // the clock moved back
  if (pollRequested_ || now >= nextPollEpoch_) {
    pollRequested_ = false;
    pollAll();
  }

  checkPower();
  if (power_.screenOn() && (dirty_ || millis() - lastRenderMs_ >= 1000)) render();
  delay(10);
}

void App::pollAll() {
  const int64_t started = time(nullptr);
  int offset = 0;
  const std::tm local = timesync::localNow(&offset);
  const std::string iso = csv::isoTime(local, offset);
  std::string rows;
  bool newAlert = false;
  for (const BatteryEntry& b : settings_.batteries) {
    model_.status.busy = "Reading " + b.name;
    if (power_.screenOn()) render();
    PollResult res = pollBattery(b);
    if (res.error != PollError::None) {
      delay(500);
      res = pollBattery(b);  // one retry
    }
    BatteryState& st = states_[b.mac];
    const bool ok = res.error == PollError::None;
    if (ok) {
      st.reading = res.reading;
      st.hasReading = true;
      st.readingEpoch = time(nullptr);
    }
    st.stale = !ok;
    if (!evaluateAlerts(st.alerts, settings_.alerts, ok ? &res.reading : nullptr).empty()) newAlert = true;
    rows += csv::row(iso, b.name, b.mac, pollErrorCode(res.error), ok ? &res.reading : nullptr);
    Serial.printf("%s %s: %s\n", iso.c_str(), b.name.c_str(), pollErrorCode(res.error));
  }
  model_.status.busy.clear();
  nextPollEpoch_ = started + settings_.interval_min * 60LL;
  if (!rows.empty()) csvOk_ = store_.ensureSd(!csvOk_) && appendCsv(local, timesync::clockValid(), rows);
  if (newAlert) {
    power_.noteActivity();
    notifyAlert(settings_.mute);
  }
  publishAll(iso);
  dirty_ = true;
}

void App::publishAll(const std::string& iso) {
  if (!settings_.mqtt.enabled) return;
  if (!power_.onUsb() && !settings_.mqtt.on_battery) return;
  connectNetwork(10000);
  if (!mqtt_.connected()) return;
  const int expire = settings_.interval_min * 60 * 3;
  for (const BatteryEntry& b : settings_.batteries) {
    const BatteryState& st = states_[b.mac];
    if (st.hasReading && !st.stale) mqtt_.publishBattery(b, st.reading, iso, expire);
  }
}

void App::connectNetwork(uint32_t timeoutMs) {
  if (portal_.active() || settings_.wifi.empty()) return;
  if (!wifi_.connected()) wifi_.connect(settings_.wifi, timeoutMs);
  if (!wifi_.connected()) return;
  if (!ntpStarted_) {
    timesync::startNtp(settings_.timezone);
    ntpStarted_ = true;
  }
  if (settings_.mqtt.enabled) mqtt_.connect(settings_.mqtt);
}

void App::checkPower() {
  if (power_.onUsb()) return;
  const int pct = power_.batteryPct();
  if (pct >= 0 && pct < kLowBatteryPct) {
    M5.Display.wakeup();
    M5.Display.setBrightness(128);
    M5.Display.fillScreen(TFT_BLACK);
    M5.Display.setFont(&fonts::FreeSansBold12pt7b);
    M5.Display.setTextColor(TFT_RED);
    M5.Display.setTextDatum(middle_center);
    M5.Display.drawString("Battery low - plug me in", M5.Display.width() / 2, M5.Display.height() / 2);
    delay(5000);
    power_.shutdown();
  }
  if (portal_.active() || power_.idleMs() < kIdleBeforeSleepMs) return;
  const int64_t secs = nextPollEpoch_ - static_cast<int64_t>(time(nullptr));
  if (secs < 5) return;  // a poll is due; stay awake for it
  saveRetained();
  mqtt_.disconnect();
  wifi_.off();
  Serial.printf("sleeping %lld s\n", static_cast<long long>(secs));
  Serial.flush();
  power_.sleepFor(static_cast<uint32_t>(secs));
}

void App::startPortal() {
  portal_.start(&settings_, [this] { saveSettings(); });
  dirty_ = true;
}

void App::saveSettings() {
  if (!store_.save(settings_)) Serial.println("config: SD write failed; kept in flash");
  dirty_ = true;
}

void App::syncStates() {
  for (auto it = states_.begin(); it != states_.end();) {
    if (settings_.findBattery(it->first) < 0) it = states_.erase(it);
    else ++it;
  }
  for (const BatteryEntry& b : settings_.batteries) states_[b.mac];  // creates missing entries
}

void App::saveRetained() {
  g_retained.magic = kMagic;
  g_retained.nextPollEpoch = nextPollEpoch_;
  for (int i = 0; i < kMaxBatteries; i++) {
    RetainedBattery& r = g_retained.bats[i];
    std::memset(r.mac, 0, sizeof r.mac);
    if (i < static_cast<int>(settings_.batteries.size())) {
      const BatteryEntry& b = settings_.batteries[i];
      std::strncpy(r.mac, b.mac.c_str(), sizeof r.mac - 1);
      r.state = states_[b.mac];
    }
  }
}

void App::restoreRetained() {
  for (const BatteryEntry& b : settings_.batteries)
    for (const RetainedBattery& r : g_retained.bats)
      if (b.mac == r.mac) states_[b.mac] = r.state;
}

void App::registerCommands() {
  console::add("status", "status      - settings and last readings", [this](const console::Args&) {
    Serial.printf("fw %s  sd %s  wifi %s  mqtt %s  usb %d  battery %d%%  next poll in %lld s\n", FW_VERSION,
                  store_.sdMounted() ? "ok" : "missing", wifi_.connected() ? wifi_.ip().c_str() : "off",
                  mqtt_.connected() ? "connected" : "off", power_.onUsb(), power_.batteryPct(),
                  static_cast<long long>(nextPollEpoch_ - static_cast<int64_t>(time(nullptr))));
    for (const BatteryEntry& b : settings_.batteries) {
      const BatteryState& st = states_[b.mac];
      Serial.printf("  %s %s %s soc %u%% %.2f V %.2f A alerts %s\n", b.name.c_str(), b.mac.c_str(),
                    st.stale ? "STALE" : "ok", st.reading.soc_pct, st.reading.voltage_v, st.reading.current_a,
                    st.alerts.any() ? alertLabel(st.alerts.firstActive()) : "none");
    }
  });
  console::add("poll", "poll        - read all batteries now", [this](const console::Args&) { pollRequested_ = true; });
  console::add("shot", "shot        - dump the screen (tools/screenshot.py)", [this](const console::Args&) {
    render();
    dumpScreenshot(*ui_.canvas());
  });
  console::add("portal", "portal      - start the setup hotspot", [this](const console::Args&) { startPortal(); });
  console::add("buzz", "buzz        - test the alert", [](const console::Args&) { notifyAlert(false); });
  console::add("reboot", "reboot      - restart", [](const console::Args&) { ESP.restart(); });
}

}  // namespace bms
```

- [ ] **Step 3: Write `src/AppUi.cpp`**

```cpp
#include <M5Unified.h>
#include <algorithm>
#include "App.h"
#include "hw/BmsScanner.h"
#include "hw/TimeSync.h"

namespace bms {
namespace {

constexpr int kIntervals[] = {1, 2, 5, 10, 15, 30, 60};

int stepInterval(int current, int dir) {
  constexpr int n = sizeof(kIntervals) / sizeof(kIntervals[0]);
  if (dir > 0) {
    for (int v : kIntervals)
      if (v > current) return v;
    return kIntervals[n - 1];
  }
  for (int i = n - 1; i >= 0; i--)
    if (kIntervals[i] < current) return kIntervals[i];
  return kIntervals[0];
}

}  // namespace

void App::handleInput() {
  const bool touchPressed = M5.Touch.getCount() > 0 && M5.Touch.getDetail().wasPressed();
  const bool anyPress = touchPressed || M5.BtnA.wasPressed() || M5.BtnB.wasPressed() || M5.BtnC.wasPressed();
  if (anyPress) {
    if (!power_.screenOn()) ignoreTouchUntilMs_ = millis() + 800;  // the first touch only wakes the screen
    power_.noteActivity();
    dirty_ = true;
  }
  if (static_cast<int32_t>(millis() - ignoreTouchUntilMs_) < 0) return;
  if (M5.BtnA.wasClicked()) back();
  if (M5.BtnB.wasClicked()) pollRequested_ = true;
  if (M5.BtnC.wasClicked()) handleAction(ui::Action::OpenSettings, 0);
  if (M5.Touch.getCount() > 0) {
    const auto& t = M5.Touch.getDetail();
    if (t.wasClicked() && t.y < M5.Display.height()) {
      const ui::Hit hit = ui_.hitAt(t.x, t.y);
      handleAction(hit.action, hit.arg);
    }
  }
}

void App::handleAction(ui::Action a, int arg) {
  using ui::Action;
  using ui::Screen;
  Settings& s = settings_;
  switch (a) {
    case Action::None:
      return;
    case Action::Back:
      back();
      break;
    case Action::OpenDetail:
      model_.selected = arg;
      model_.confirmRemove = false;
      model_.screen = Screen::Detail;
      break;
    case Action::OpenSettings:
      model_.screen = Screen::Settings;
      break;
    case Action::OpenPair:
      model_.screen = Screen::Pair;
      model_.found.clear();
      model_.scanned = false;
      break;
    case Action::OpenAlerts:
      model_.screen = Screen::Alerts;
      break;
    case Action::RefreshNow:
      pollRequested_ = true;
      break;
    case Action::ToggleShowAll:
      model_.showAll = !model_.showAll;
      if (!model_.scanned) break;
      [[fallthrough]];
    case Action::StartScan:
      model_.status.busy = "Scanning";
      render();
      model_.found = scanForBatteries(6000, !model_.showAll);
      model_.scanned = true;
      model_.status.busy.clear();
      break;
    case Action::AddFound:
      if (arg >= 0 && arg < static_cast<int>(model_.found.size())) {
        const FoundDevice& f = model_.found[arg];
        if (s.addBattery({f.name.empty() ? f.mac : f.name, f.mac, f.addr_type})) {
          saveSettings();
          syncStates();
          pollRequested_ = true;
          model_.screen = Screen::Home;
        }
      }
      break;
    case Action::RemoveBattery:
      if (!model_.confirmRemove) {
        model_.confirmRemove = true;
        break;
      }
      if (arg >= 0 && arg < static_cast<int>(s.batteries.size())) {
        s.removeBattery(s.batteries[arg].mac);
        saveSettings();
        syncStates();
      }
      model_.confirmRemove = false;
      model_.screen = Screen::Home;
      break;
    case Action::IntervalDown:
    case Action::IntervalUp: {
      s.interval_min = stepInterval(s.interval_min, a == Action::IntervalUp ? 1 : -1);
      const int64_t latest = static_cast<int64_t>(time(nullptr)) + s.interval_min * 60LL;
      if (nextPollEpoch_ > latest) nextPollEpoch_ = latest;
      saveSettings();
      break;
    }
    case Action::BrightnessDown:
      s.display.brightness_pct = std::max(10, s.display.brightness_pct - 10);
      saveSettings();
      break;
    case Action::BrightnessUp:
      s.display.brightness_pct = std::min(100, s.display.brightness_pct + 10);
      saveSettings();
      break;
    case Action::ToggleMqtt:
      s.mqtt.enabled = !s.mqtt.enabled;
      saveSettings();
      if (s.mqtt.enabled) connectNetwork(10000);
      else mqtt_.disconnect();
      break;
    case Action::ToggleMute:
      s.mute = !s.mute;
      saveSettings();
      break;
    case Action::StartPortal:
      startPortal();
      break;
    case Action::LimitDown:
      adjustLimit(arg, -1);
      saveSettings();
      break;
    case Action::LimitUp:
      adjustLimit(arg, 1);
      saveSettings();
      break;
  }
  dirty_ = true;
}

void App::back() {
  model_.confirmRemove = false;
  model_.screen = model_.screen == ui::Screen::Alerts ? ui::Screen::Settings : ui::Screen::Home;
  dirty_ = true;
}

// Order matches Ui::drawAlerts: SOC low, cell low, cell high, spread, temp high, missed polls.
void App::adjustLimit(int index, int dir) {
  AlertLimits& l = settings_.alerts;
  switch (index) {
    case 0: l.soc_low_pct = std::max(0, std::min(100, l.soc_low_pct + 5 * dir)); break;
    case 1: l.cell_low_v = std::max(2.0f, std::min(4.5f, l.cell_low_v + 0.05f * dir)); break;
    case 2: l.cell_high_v = std::max(2.0f, std::min(4.5f, l.cell_high_v + 0.05f * dir)); break;
    case 3: l.cell_spread_mv = std::max(10, std::min(1000, l.cell_spread_mv + 10 * dir)); break;
    case 4: l.temp_high_c = std::max(20, std::min(100, l.temp_high_c + 5 * dir)); break;
    case 5: l.missed_polls = std::max(1, std::min(20, l.missed_polls + dir)); break;
    default: break;
  }
}

void App::render() {
  updateModel();
  ui_.render(model_);
  lastRenderMs_ = millis();
  dirty_ = false;
}

void App::updateModel() {
  const int64_t now = time(nullptr);
  model_.settings = &settings_;
  model_.batteries.clear();
  for (const BatteryEntry& b : settings_.batteries) {
    const BatteryState& st = states_[b.mac];
    ui::BatteryView v;
    v.entry = b;
    v.hasReading = st.hasReading;
    v.reading = st.reading;
    v.stale = st.stale;
    v.alerts = st.alerts;
    v.ageS = st.hasReading && now > st.readingEpoch ? static_cast<uint32_t>(now - st.readingEpoch) : 0;
    model_.batteries.push_back(v);
  }
  if (model_.selected >= static_cast<int>(model_.batteries.size())) {
    model_.selected = 0;
    if (model_.screen == ui::Screen::Detail) model_.screen = ui::Screen::Home;
  }
  ui::StatusView& s = model_.status;
  s.clockValid = timesync::clockValid();
  if (s.clockValid) {
    const std::tm t = timesync::localNow();
    s.clock = ui::fmt("%02d:%02d", t.tm_hour, t.tm_min);
  } else {
    s.clock = "--:--";
  }
  s.wifi = wifi_.connected();
  s.mqttEnabled = settings_.mqtt.enabled;
  s.mqttConnected = mqtt_.connected();
  s.deviceBatteryPct = power_.batteryPct();
  s.onUsb = power_.onUsb();
  s.nextPollS = static_cast<int>(std::max<int64_t>(0, nextPollEpoch_ - now));
  s.sdOk = store_.sdMounted() && csvOk_;
  s.portal = portal_.active();
  model_.ip = wifi_.ip();
}

}  // namespace bms
```

- [ ] **Step 4: Replace `src/main.cpp`**

```cpp
#include <Arduino.h>
#include "App.h"

static bms::App app;

void setup() { app.setup(); }

void loop() { app.loop(); }
```

- [ ] **Step 5: Build, run the native suite, flash**

Run: `pio test -e native` — Expected: all suites pass.
Run: `pio run -e core2 -t upload --upload-port $PORT` — Expected: `SUCCESS`.
Run: `$PY tools/serial_cmd.py $PORT --reset --listen 45 --wait 3 status`
Expected: the boot line, `Joining WiFi`, two poll lines with `ok`, then `status` shows both batteries `ok` with SOC and voltage.
Run: `$PY tools/screenshot.py $PORT $SHOTS/app-home.png` and open it. Expected: Home with two live cards.

- [ ] **Step 6: On-device checklist (needs the user)**

Walk the user through each item; record pass/fail:
1. Tap a card: the detail screen opens; button A returns Home.
2. Button C → Settings: interval `-`/`+` steps 1, 2, 5, 10, 15, 30, 60; brightness changes the screen; the status bar countdown follows the new interval.
3. Settings → Alerts: raise SOC low to 100 %; at the next poll (button B) the device vibrates and beeps once and the cards turn red; button B again: no second alert. Set it back to 20 %.
4. Settings → Pair → Scan: both batteries show `saved`.
5. Settings → Network: the hotspot banner appears; the phone form lists the saved networks.
6. Mute on, repeat step 3: no sound or vibration.
7. Unplug USB: after a poll and 30 s idle the screen goes dark (`sleeping N s` on serial if still attached); it wakes at the next poll, polls, and sleeps again; a touch wakes it and shows the last readings with their age.
8. Plug USB back in: it stays awake.
9. Pull the SD card while running: `NO SD` appears after the next poll; reinsert: it clears after the next poll.
10. Home Assistant (if a broker is configured): `ECO1A2B` and `ECO3C4D` update every interval.
11. On the Mac: `/Volumes/NO NAME/bms-monitor/logs/<today>.csv` has one row per battery per poll; `config.ini` reflects the settings changed above.

- [ ] **Step 7: Commit**

```bash
git add src/App.h src/App.cpp src/AppUi.cpp src/main.cpp
git commit -m "Wire the app: poll loop, touch actions, MQTT, CSV, deep sleep

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

---

### Task 15: README

**Files:**
- Create: `README.md`

- [ ] **Step 1: Write `README.md`**

````markdown
# M5 Core2 BMS Monitor

Firmware for an M5Stack Core2 that reads Eco-Worthy LiFePO4 batteries over Bluetooth,
shows them on the touchscreen, logs every reading to the SD card, and publishes to
Home Assistant over MQTT.

Design: `docs/superpowers/specs/2026-12-17-m5-bms-monitor-design.md`

## Build and flash

```bash
pio test -e native                                                   # unit tests on the Mac
pio run -e core2 -t upload --upload-port /dev/cu.usbserial-XXXX
```

Upload runs at 230400 baud; faster speeds corrupt transfers through this Mac's driver.

## First use

1. Put a FAT32 microSD card in the Core2. The device creates `bms-monitor/config.ini`.
2. On first boot with no known WiFi, the device opens the hotspot `BMS-Monitor-Setup`.
   Join it from a phone; the form takes a WiFi network and the MQTT broker.
3. Button C → Settings → Pair → Scan, then tap each battery. Batteries keep their BLE
   name (`ECO1A2B`), which matches the label on the battery.

Buttons: A = Home/Back, B = Refresh now, C = Settings.

## Files on the SD card

- `bms-monitor/config.ini` — all settings. Edit it on a PC; the device reads it at boot.
  The device rewrites it when you change something on screen, keeping unknown keys but
  not comments. Rename a battery by editing `name` in its `[batteryN]` section.
- `bms-monitor/logs/YYYY-MM-DD.csv` — one row per battery per reading.
  `unsynced.csv` holds readings taken before the clock was ever set.

## MQTT

- `bms-monitor/<device>/status` — `online` / `offline`
- `bms-monitor/<device>/<mac>/state` — JSON with every field of a CSV row
- Home Assistant discovery under `homeassistant/sensor/bms_<mac>/…`; each battery
  appears as its own device. Sensors go unavailable after three missed intervals.

## Serial console

115200 baud. `help` lists commands: `status`, `poll`, `shot`, `portal`, `buzz`, `reboot`.

```bash
PY=/opt/homebrew/opt/platformio/libexec/bin/python
$PY tools/serial_cmd.py /dev/cu.usbserial-XXXX status
$PY tools/screenshot.py /dev/cu.usbserial-XXXX screen.png
```

## Restore the factory firmware

The original flash is in `firmware-backup/` (not in git; checksum in `SHA256SUMS`):

```bash
esptool --port /dev/cu.usbserial-XXXX --baud 230400 write-flash 0 firmware-backup/core2-factory-20261217.bin
```

## Protocol reference

`tools/bms_scanner.py` and `tools/eco_worthy_monitor.py` are the original desktop
scripts; `tools/capture_frames.py` records raw frames, and `tools/captures/` holds the
frames the unit tests use.
````

- [ ] **Step 2: Commit**

```bash
git add README.md
git commit -m "Add README

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>"
```

---

## Notes for the executor

- On-device steps that need the user (moving the SD card, tapping the screen, joining the hotspot, unplugging USB) are marked; ask, then wait for the answer.
- Never flash above 230400 baud on this Mac.
- If a hardware step fails, use superpowers:systematic-debugging before changing code; the serial console and `tools/screenshot.py` are the main probes.
