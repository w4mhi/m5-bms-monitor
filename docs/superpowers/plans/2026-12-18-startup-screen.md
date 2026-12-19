# Startup Screen and Header Battery Colour Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Show the user's brand logo with callsign and a status line while the Core2 cold-boots, and colour the header's device-battery icon green/amber/red by its charge.

**Architecture:** Pure rules (`view::deviceBatteryLevel`, `view::splashRemainingMs`) live in `src/core/ViewMath` and are unit-tested natively. A Python tool converts the logo to an embedded PNG array; `src/ui/Splash.cpp` draws the startup screen into the UI canvas; `App::setup` shows it on cold boots only.

**Tech Stack:** PlatformIO (espressif32@9.0.0, Arduino), M5Unified/M5GFX (`drawPng`, smooth VLW fonts), Unity native tests, Python 3 + Pillow.

## Global Constraints

- Spec: `docs/superpowers/specs/2026-12-18-startup-screen-design.md` (approved). Exact values come from it.
- Branch `startup-screen` (from `main` f34dd31). Commit only there; never push. Commit trailer: `Co-Authored-By: <your model> <noreply@anthropic.com>`.
- `pio test -e native` must pass; `pio run -e core2` must build with no warnings in `src/`.
- Device: `/dev/cu.usbserial-XXXX`. Opening the serial port restarts the Core2 — the user dislikes needless restarts: flash and capture only where a task says so, ONE capture session per check, `--listen 12` or more (30 when a real poll must finish). Flash: `pio run -e core2 -t upload --upload-port /dev/cu.usbserial-XXXX` (230400 baud is pinned). Device tools: `/opt/homebrew/opt/platformio/libexec/bin/python`; Pillow + pyserial: `.venv/bin/python` (if missing: `python3 -m venv` there and `pip install pillow pyserial`).
- Never change the saved theme/unit on the device (use `demo theme`, not saved). Leave the device on its main view, demo off, saved theme.
- Secrets: never print or record WiFi/MQTT/hotspot passwords; filter `pass`/`pwd` lines from serial output you quote. Never start the setup portal.
- SD card: never touch anything outside `/bms-monitor/`.

---

### Task 1: Header device-battery colour (BMS-51)

**Files:**
- Modify: `src/core/ViewMath.{h,cpp}`, `test/test_viewmath/test_main.cpp`, `src/ui/Chrome.cpp` (`deviceBattery`), `src/ui/Ui.cpp` (Classic status bar, ~line 186-200)

**Interfaces:**
- Produces: `constexpr int view::kDeviceBatteryLowPct = 20;` and `view::Signal view::deviceBatteryLevel(int pct);`

- [ ] **Step 1: Failing test** in `test/test_viewmath/test_main.cpp` (register in `main`):

```cpp
void test_device_battery_level() {
  TEST_ASSERT_EQUAL(static_cast<int>(Signal::None), static_cast<int>(deviceBatteryLevel(-1)));
  TEST_ASSERT_EQUAL(static_cast<int>(Signal::Good), static_cast<int>(deviceBatteryLevel(100)));
  TEST_ASSERT_EQUAL(static_cast<int>(Signal::Good), static_cast<int>(deviceBatteryLevel(50)));
  TEST_ASSERT_EQUAL(static_cast<int>(Signal::Fair), static_cast<int>(deviceBatteryLevel(49)));
  TEST_ASSERT_EQUAL(static_cast<int>(Signal::Fair), static_cast<int>(deviceBatteryLevel(20)));
  TEST_ASSERT_EQUAL(static_cast<int>(Signal::Poor), static_cast<int>(deviceBatteryLevel(19)));
  TEST_ASSERT_EQUAL(static_cast<int>(Signal::Poor), static_cast<int>(deviceBatteryLevel(0)));
}
```

  Run `pio test -e native` — Expected: compile error (`deviceBatteryLevel` undeclared).

- [ ] **Step 2: Implement.** `src/core/ViewMath.h`, next to `socLevel`:

```cpp
constexpr int kDeviceBatteryLowPct = 20;
// The Core2's own battery in the header: Good at kSocGoodPct and up, Fair from kDeviceBatteryLowPct, Poor below,
// None when unknown (pct < 0).
Signal deviceBatteryLevel(int pct);
```

  `src/core/ViewMath.cpp` (inside the existing `namespace bms::view` block):

```cpp
Signal deviceBatteryLevel(int pct) {
  if (pct < 0) return Signal::None;
  if (pct >= kSocGoodPct) return Signal::Good;
  if (pct >= kDeviceBatteryLowPct) return Signal::Fair;
  return Signal::Poor;
}
```

  Run tests — Expected: all pass.

- [ ] **Step 3: HUD and Neon header.** In `chrome::deviceBattery` (`src/ui/Chrome.cpp`) replace `const uint16_t col = known && pct < 20 ? st.red : st.label;` with the level colour: `Good → st.green`, `Fair → st.amber`, `Poor → st.red`, `None → st.label` (a small local switch or helper in Chrome.cpp). Outline, nub, fill and percentage use `col`; the bolt keeps `st.accent`. Update the `ChromeStyle` comment ("red the low device battery") to say the device battery uses green/amber/red.

- [ ] **Step 4: Classic status bar** (`src/ui/Ui.cpp`, the non-busy branch that builds `"USB 100%  next 4:21"`): keep the three fallback forms and the fitting logic, but draw the `USB/BAT nn%` part in the level colour (`palette ok / warn / alert` for Good / Fair / Poor, `theme::kText` for None) and the rest (`  next m:ss` / ` m:ss`) in `theme::kText`. Right alignment must stay exactly as today (draw the tail right-aligned at `c.width() - 4`, then the head right-aligned at the tail's left edge). The third form `USB 4:21` has no percentage: colour `USB`/`BAT` like the percentage form would.

- [ ] **Step 5:** `pio test -e native` all pass; `pio run -e core2` no `src/` warnings. No flash in this task (Task 3 flashes once for both features). Commit: `Header: device battery green/amber/red by charge (BMS-51)`.

---

### Task 2: Logo converter, embedded logo, startup-screen drawing

**Files:**
- Create: `tools/make_splash.py`, `tools/test_make_splash.py`, `tools/splash/logo.png`, `src/ui/splash/splash_logo.h`, `src/ui/Splash.h`, `src/ui/Splash.cpp`
- Modify: `src/core/ViewMath.{h,cpp}`, `test/test_viewmath/test_main.cpp`, `src/ui/Ui.{h,cpp}`

**Interfaces:**
- Produces: `uint32_t view::splashRemainingMs(uint32_t shownAtMs, uint32_t nowMs, uint32_t minMs);` `constexpr uint32_t view::kSplashMinMs = 2000;` `void ui::splash::draw(lgfx::LovyanGFX& g, const std::string& status);` `void ui::Ui::showSplash(const std::string& status);` (draws into the canvas and pushes it; draws straight to `M5.Display` when there is no canvas).

- [ ] **Step 1: Converter test first** — `tools/test_make_splash.py` (stdlib `unittest` + Pillow, temp dirs via `tempfile`):

```python
import io, os, sys, tempfile, unittest
from PIL import Image
sys.path.insert(0, os.path.dirname(__file__))
import make_splash


class MakeSplashTest(unittest.TestCase):
    def _src(self, d, size=(400, 300), box=(100, 50, 300, 250), colour=(5, 140, 201)):
        im = Image.new("RGB", size, (0, 0, 0))
        im.paste(colour, box)  # a 200x200 coloured square on black
        p = os.path.join(d, "src.png")
        im.save(p)
        return p

    def test_trims_black_and_fits_the_box(self):
        with tempfile.TemporaryDirectory() as d:
            png, w, h = make_splash.build_png(self._src(d), 260, 192)
            self.assertEqual((w, h), (192, 192))  # square content, limited by the height
            im = Image.open(io.BytesIO(png))
            self.assertEqual(im.size, (192, 192))
            self.assertEqual(im.format, "PNG")
            self.assertNotEqual(im.convert("RGB").getpixel((96, 96)), (0, 0, 0))

    def test_keeps_aspect_for_wide_content(self):
        with tempfile.TemporaryDirectory() as d:
            src = self._src(d, size=(800, 300), box=(100, 100, 700, 200))  # 600x100
            _, w, h = make_splash.build_png(src, 260, 192)
            self.assertEqual(w, 260)
            self.assertAlmostEqual(h, 43, delta=1)

    def test_header_is_a_c_array(self):
        with tempfile.TemporaryDirectory() as d:
            out = os.path.join(d, "splash_logo.h")
            make_splash.main([self._src(d), out])
            text = open(out).read()
            self.assertIn("kSplashLogo[]", text)
            self.assertIn("kSplashLogoW = 192", text)
            self.assertIn("kSplashLogoH = 192", text)


if __name__ == "__main__":
    unittest.main()
```

  Run `.../pilvenv/bin/python tools/test_make_splash.py` — Expected: `ModuleNotFoundError: make_splash`.

- [ ] **Step 2: Converter** — `tools/make_splash.py`:

```python
#!/usr/bin/env python3
"""Convert a logo (PNG/BMP/JPG on a black background) into the embedded startup-screen image.

Trims the black margins (luminance <= 24), fits the content into BOX_W x BOX_H keeping its aspect, and writes a
compressed PNG as a C array with its size:

  python tools/make_splash.py tools/splash/logo.png src/ui/splash/splash_logo.h
"""
import io
import sys

from PIL import Image

BOX_W, BOX_H = 260, 192
BLACK_LEVEL = 24


def build_png(src, box_w=BOX_W, box_h=BOX_H):
    im = Image.open(src).convert("RGB")
    bbox = im.convert("L").point(lambda v: 255 if v > BLACK_LEVEL else 0).getbbox()
    if bbox is None:
        raise SystemExit(f"{src}: the image is all black")
    im = im.crop(bbox)
    scale = min(box_w / im.width, box_h / im.height)
    size = (max(1, round(im.width * scale)), max(1, round(im.height * scale)))
    im = im.resize(size, Image.LANCZOS)
    buf = io.BytesIO()
    im.save(buf, "PNG", optimize=True)
    return buf.getvalue(), im.width, im.height


def write_header(path, data, w, h, src):
    rows = [", ".join(f"0x{b:02X}" for b in data[i:i + 16]) for i in range(0, len(data), 16)]
    with open(path, "w") as f:
        f.write(f"// Generated by tools/make_splash.py from {src}. Do not edit.\n#pragma once\n#include <cstdint>\n\n")
        f.write(f"constexpr int kSplashLogoW = {w};\nconstexpr int kSplashLogoH = {h};\n")
        f.write("alignas(4) static const uint8_t kSplashLogo[] = {\n  " + ",\n  ".join(rows) + "\n};\n")


def main(argv):
    if len(argv) != 2:
        raise SystemExit("usage: make_splash.py SOURCE_IMAGE OUT_HEADER")
    data, w, h = build_png(argv[0])
    write_header(argv[1], data, w, h, argv[0].replace("\\", "/"))
    print(f"{argv[1]}: {w}x{h}, {len(data)} bytes")


if __name__ == "__main__":
    main(sys.argv[1:])
```

  Run the test — Expected: 3 pass.

- [ ] **Step 3: The logo.** Downscale the user's source (the original 1080×1080 BMP is 4.6 MB; don't commit it):

```bash
.venv/bin/python -I -c "
from PIL import Image
im = Image.open('path/to/Logo_COL.bmp').convert('RGB')
im.thumbnail((512, 512), Image.LANCZOS); im.save('tools/splash/logo.png', optimize=True)"
.venv/bin/python tools/make_splash.py tools/splash/logo.png src/ui/splash/splash_logo.h
```

  Expected: about 186×192 (the content's aspect is 782:808) and roughly 25–35 KB.

- [ ] **Step 4: Failing test** for the hold helper (register in `main`):

```cpp
void test_splash_remaining() {
  TEST_ASSERT_EQUAL_UINT32(2000, splashRemainingMs(1000, 1000, 2000));
  TEST_ASSERT_EQUAL_UINT32(500, splashRemainingMs(1000, 2500, 2000));
  TEST_ASSERT_EQUAL_UINT32(0, splashRemainingMs(1000, 3000, 2000));
  TEST_ASSERT_EQUAL_UINT32(0, splashRemainingMs(1000, 9000, 2000));
  TEST_ASSERT_EQUAL_UINT32(1000, splashRemainingMs(0xFFFFFF00u, 0xFFFFFF00u + 1000u, 2000));  // millis() wrap
}
```

  Then implement in `src/core/ViewMath.{h,cpp}`:

```cpp
constexpr uint32_t kSplashMinMs = 2000;
// Time the startup screen must still stay up: minMs after shownAtMs, 0 once that has passed. Wrap-safe.
uint32_t splashRemainingMs(uint32_t shownAtMs, uint32_t nowMs, uint32_t minMs);
```

```cpp
uint32_t splashRemainingMs(uint32_t shownAtMs, uint32_t nowMs, uint32_t minMs) {
  const uint32_t elapsed = nowMs - shownAtMs;
  return elapsed >= minMs ? 0 : minMs - elapsed;
}
```

- [ ] **Step 5: Drawing** — `src/ui/Splash.h` / `.cpp` (namespace `bms::ui::splash`):
  - `void draw(lgfx::LovyanGFX& g, const std::string& status);`
  - Fill black; `g.drawPng(kSplashLogo, sizeof(kSplashLogo), (320 - kSplashLogoW) / 2, 22);`
  - Callsign: `constexpr const char* kCallsign = "W4MHI";` in `neon::titleFont()` (Orbitron Bold 16), colour 0x0479 (#058CC9), right edge x 314, top y 3. Draw smooth fonts the way `neon::text` does (`src/ui/NeonWidgets.cpp`: font, colour without background, datum top-left) — reuse `neon::text`/`neon::textW` rather than copying them.
  - Status: `status + " · v" FW_VERSION` (UTF-8 middle dot `\xC2\xB7`) in `neon::smallFont()` (Rajdhani Bold 17), colour 0x8C72, centred on x 160, top y 220. If `status` is empty, only `v<FW_VERSION>`.
  - `Ui::showSplash(const std::string& status)` (`src/ui/Ui.{h,cpp}`): `splash::draw(*gfx_, status)` then push the canvas as `Ui::render` does (or draw straight to `M5.Display` when there's no canvas).

- [ ] **Step 6:** `pio test -e native` all pass; `pio run -e core2` no `src/` warnings; report the flash use (main: 31.9 %). No flash in this task. Commit: `Startup screen: logo converter, embedded logo and drawing (BMS-57)`.

---

### Task 3: Show it on cold boots; console `splash`; README; device check

**Files:**
- Modify: `src/App.{h,cpp}`, `src/AppUi.cpp` (only if needed), `tools/demo_sheet.py`, `README.md`

**Interfaces:**
- Consumes: Task 1 and 2 APIs.

- [ ] **Step 1: Boot sequence** (`App::setup`, `src/App.cpp`). Only when `power_.wakeReason() == WakeReason::ColdBoot`:
  - Right after `power_.begin()`: `ui_.begin()` (move it up from after `mqtt_.setDeviceId`; check it doesn't depend on settings — it allocates the sprite), `power_.update(DisplaySettings{})` to light the backlight with the defaults, `ui_.showSplash("Starting")`, and remember `splashShownMs_ = millis()`.
  - Before `store_.begin()`: `ui_.showSplash("Reading settings")`; after `settings_ = store_.load()`: `power_.update(settings_.display)` (saved brightness).
  - Before `NimBLEDevice::init`: `ui_.showSplash("Starting Bluetooth")`.
  - In the existing cold-boot WiFi block, replace `model_.status.busy = "Joining WiFi"; render();` with `ui_.showSplash("Joining WiFi");` (the portal branch is unchanged: its first poll renders the busy screen, which replaces the splash).
  - At the end of setup, before `dirty_ = true`: if the splash is still the last thing drawn (no `render()` since), wait `view::splashRemainingMs(splashShownMs_, millis(), view::kSplashMinMs)` ms (`delay` is fine at boot).
  - Other wakes: unchanged order and behaviour (`ui_.begin()` still runs once — keep a single call site that works for both paths).
- [ ] **Step 2: Console `splash [text]`** (in `registerCommands`): `ui_.showSplash(text or "Starting")`, set `splashHoldUntilMs_ = millis() + 15000`. In `App::loop`, don't render while `millis()` is before `splashHoldUntilMs_` (wrap-safe comparison: `(int32_t)(splashHoldUntilMs_ - millis()) > 0`). `shot`: while held, dump the canvas without calling `render()`. Any touch/button ends the hold. Help text: `splash [text] - show the startup screen for 15 s (screenshots)`.
- [ ] **Step 3: `tools/demo_sheet.py`**: add an extra (non-sheet) shot `splash` with commands `["splash Joining WiFi"]`; mention it in the docstring and the README tool paragraph.
- [ ] **Step 4: README**: a short "Startup screen" section (what shows, only on power-on/reset/after flashing, at least 2 s, the steps; how to change the logo: replace `tools/splash/logo.png` and run `tools/make_splash.py tools/splash/logo.png src/ui/splash/splash_logo.h`, then rebuild and flash; the callsign is `kCallsign` in `src/ui/Splash.cpp`) and in the Header section the device battery colours (green ≥ 50 %, amber 20–49 %, red below 20 %). Add `splash` to the console table.
- [ ] **Step 5: Verify on the device.** Tests, build, flash once. ONE capture session:
  `.../pilvenv/bin/python tools/demo_sheet.py /dev/cu.usbserial-XXXX --theme hud --only demo2,splash --screens /tmp/startup-t3`
  View both: `demo2.png` header shows the device battery in green (USB, 100 %) with its percentage; `splash.png` shows the logo, `W4MHI` top-right and `Joining WiFi · v0.1.0`. Compare `demo2.png` with `docs/screens/hud/demo2.png` from y 24 down: identical. Commit (code and README only; copy `splash.png` to `docs/screens/startup.png` and reference it in the README section): `Startup screen on cold boot; splash console command; README (BMS-57)`.
  The controller then asks the user to power-cycle the Core2 to see the real startup screen.
