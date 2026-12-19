# Charge / Discharge Mark Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A large ▲ (charging, steady) / ▼ (discharging, blinking 1 s on / 1 s off) next to each battery's charge % on every battery screen of HUD, Neon and Classic.

**Architecture:** Three pure rules in `src/core/ViewMath` (mark, blink phase, second change) are unit-tested natively. The app sets `Model::blinkOn` per frame and redraws on each change of the second; each theme draws the mark with its own helper in its own files.

**Tech Stack:** PlatformIO (espressif32@9.0.0, Arduino), M5Unified/M5GFX, Unity native tests, Python 3 + Pillow (tools).

## Global Constraints

- Spec: `docs/superpowers/specs/2026-12-18-direction-mark-design.md` (approved). Sizes, positions, colours and the rule come from it; the approved mockups are not kept (the real screens are in `docs/screens/`).
- Branch `direction-mark` (from `main` 2eadbe0). Commit only there; never push. Commit trailer: `Co-Authored-By: <your model> <noreply@anthropic.com>`.
- `pio test -e native` must pass; `pio run -e core2` must build with no warnings in `src/`.
- Colour = the battery's own colour in the theme (green/amber/red by level, red on alert). No new colours. Small existing labels stay and don't blink.
- Device: `/dev/cu.usbserial-XXXX`. Opening the serial port restarts the Core2 and the user dislikes needless restarts: Tasks 1–3 do NOT touch the device. Task 4 flashes once and captures in ONE serial session (`--listen 12` or more). Flash: `pio run -e core2 -t upload --upload-port /dev/cu.usbserial-XXXX` (230400 baud is pinned). Device tools: `/opt/homebrew/opt/platformio/libexec/bin/python`; Pillow + pyserial: `.venv/bin/python`.
- Never change the saved theme/unit on the device (use `demo theme`, not `ui theme`). Leave the device on its main view, demo off, saved theme.
- Secrets: never print or record WiFi/MQTT/hotspot passwords; filter `pass`/`pwd` lines from serial output you quote. Never start the setup portal. Never commit a screenshot of the setup banner.
- SD card: never touch anything outside `/bms-monitor/`.

---

### Task 1: Rules, blink phase in the model, redraw on each second

**Files:**
- Modify: `src/core/ViewMath.{h,cpp}`, `test/test_viewmath/test_main.cpp`, `src/ui/UiTypes.h` (`Model`), `src/App.{h,cpp}`, `src/AppUi.cpp` (`updateModel`)

**Interfaces:**
- Produces: `enum class view::Mark : uint8_t { None, Up, Down };` `view::Mark view::directionMark(bool hasReading, bool stale, float current_a);` `bool view::blinkOn(uint32_t ms);` `bool view::secondChanged(uint32_t lastMs, uint32_t nowMs);` `bool ui::Model::blinkOn` (true = draw ▼ marks this frame).

- [ ] **Step 1: Failing tests** in `test/test_viewmath/test_main.cpp` (register each in `main`):

```cpp
void test_direction_mark() {
  TEST_ASSERT_EQUAL(static_cast<int>(Mark::Up), static_cast<int>(directionMark(true, false, 0.10f)));
  TEST_ASSERT_EQUAL(static_cast<int>(Mark::Up), static_cast<int>(directionMark(true, false, 4.2f)));
  TEST_ASSERT_EQUAL(static_cast<int>(Mark::Down), static_cast<int>(directionMark(true, false, -0.10f)));
  TEST_ASSERT_EQUAL(static_cast<int>(Mark::Down), static_cast<int>(directionMark(true, false, -6.8f)));
  TEST_ASSERT_EQUAL(static_cast<int>(Mark::None), static_cast<int>(directionMark(true, false, 0.05f)));
  TEST_ASSERT_EQUAL(static_cast<int>(Mark::None), static_cast<int>(directionMark(true, false, -0.05f)));
  TEST_ASSERT_EQUAL(static_cast<int>(Mark::None), static_cast<int>(directionMark(false, false, -6.8f)));
  TEST_ASSERT_EQUAL(static_cast<int>(Mark::None), static_cast<int>(directionMark(true, true, -6.8f)));
}

void test_blink_on() {
  TEST_ASSERT_TRUE(blinkOn(0));
  TEST_ASSERT_TRUE(blinkOn(999));
  TEST_ASSERT_FALSE(blinkOn(1000));
  TEST_ASSERT_FALSE(blinkOn(1999));
  TEST_ASSERT_TRUE(blinkOn(2000));
}

void test_second_changed() {
  TEST_ASSERT_FALSE(secondChanged(1000, 1999));
  TEST_ASSERT_TRUE(secondChanged(1999, 2000));
  TEST_ASSERT_TRUE(secondChanged(1500, 3200));
  TEST_ASSERT_FALSE(secondChanged(5000, 5000));
}
```

  Run `pio test -e native` — Expected: compile errors (`Mark`, `directionMark`, `blinkOn`, `secondChanged` undeclared).

- [ ] **Step 2: Implement** in `src/core/ViewMath.h`, after `Flow flow(float current_a);`:

```cpp
// The large charge/discharge mark beside a battery's %: Up while charging, Down while discharging (it blinks), None
// when idle, stale or without a reading.
enum class Mark : uint8_t { None, Up, Down };
Mark directionMark(bool hasReading, bool stale, float current_a);
// Blink phase of Down marks: shown in even seconds.
bool blinkOn(uint32_t ms);
// True when nowMs is in a later second than lastMs: the app redraws once per second on these changes.
bool secondChanged(uint32_t lastMs, uint32_t nowMs);
```

  and in `src/core/ViewMath.cpp` (inside `namespace bms::view`):

```cpp
Mark directionMark(bool hasReading, bool stale, float current_a) {
  if (!hasReading || stale) return Mark::None;
  switch (flow(current_a)) {
    case Flow::Charging: return Mark::Up;
    case Flow::Discharging: return Mark::Down;
    default: return Mark::None;
  }
}

bool blinkOn(uint32_t ms) { return (ms / 1000) % 2 == 0; }

bool secondChanged(uint32_t lastMs, uint32_t nowMs) { return lastMs / 1000 != nowMs / 1000; }
```

  Run tests — Expected: all pass.

- [ ] **Step 3: Model and app.**
  - `src/ui/UiTypes.h`, in `struct Model` after `int pulse = -1;`: `bool blinkOn = true;  // draw discharge (Down) marks this frame: view::blinkOn, forced on for shot`
  - `src/App.h`, next to `animating_`: `bool forceBlinkOn_ = false;  // shot: render with the blink phase on`
  - `src/AppUi.cpp` `updateModel`, next to `model_.pulse = ...`: `model_.blinkOn = forceBlinkOn_ || view::blinkOn(millis());`
  - `src/App.cpp` `loop`: replace `const uint32_t frameMs = animating_ ? kPulseFrameMs : 1000;` and the render condition with:

```cpp
  // Animating: a frame every kPulseFrameMs. Otherwise once per second, on each change of the second, so the
  // blinking discharge marks show each phase once.
  const uint32_t now = millis();
  const bool due = animating_ ? now - lastRenderMs_ >= kPulseFrameMs : view::secondChanged(lastRenderMs_, now);
```

    and `if (power_.screenOn() && !held && (dirty_ || due)) render();` (keep the existing comment and `held` line).
  - `shot` command: `forceBlinkOn_ = true; render(); forceBlinkOn_ = false;` in place of `render();` (keep its comment).

- [ ] **Step 4:** `pio test -e native` all pass; `pio run -e core2` no `src/` warnings. Commit: `Direction mark: rules, blink phase, redraw on each second (BMS-60)`.

---

### Task 2: HUD marks on every battery screen

**Files:**
- Modify: `src/ui/Hud.h` / `src/ui/HudWidgets.cpp` (one helper), `src/ui/HudViews.cpp` (`drawPanel`, `drawSingle`, `drawGridPanel`, `drawCells`)

**Interfaces:**
- Consumes: `view::directionMark`, `ui::Model::blinkOn` (Task 1).
- Produces: `void hud::directionMark(lgfx::LovyanGFX& g, const BatteryView& b, bool blinkOn, int cx, int top, int w, int h);` — draws nothing for `Mark::None`, nothing for `Mark::Down` when `!blinkOn`; else a filled triangle w × h (Up: apex at top; Down: apex at the bottom), centred on cx, top at `top`, in `batteryColor(b)`.

- [ ] **Step 1:** Add the helper (declare in `Hud.h` next to the other widgets; `fillTriangle`).
- [ ] **Step 2:** Call it on each screen with the spec's sizes and positions:
  - `drawPanel` (2 batteries): 18 × 12, `cx` of the gauge, top `cy + 23`.
  - `drawSingle`: 18 × 12, cx 80, top 134 (under "SOC", above the name).
  - `drawGridPanel`: 14 × 11, 6 px right of the drawn %, vertically centred on the digits (`y + 41` is their centre line today — verify against `socAt`). Make the SOC fit loop reserve 6 + 14 + 6 px (`socW(...) + 26 > valuesX - 6 - (x + 8)`), so a wide % (e.g. 100%) takes the next smaller style instead of touching V/A. To place the mark you need the drawn %'s right edge: `x + 8 + socW(g, st, b)` for the chosen style.
  - `drawCells`: 14 × 11, 8 px after the title text, vertically centred on its caps.
- [ ] **Step 3:** `pio test -e native` all pass; `pio run -e core2` no `src/` warnings. No device in this task (Task 4 flashes once and checks every screen). Commit: `HUD: charge/discharge mark on every battery screen (BMS-60)`.

---

### Task 3: Neon marks on every battery screen

**Files:**
- Modify: `src/ui/Neon.h` / `src/ui/NeonWidgets.cpp` (one helper), `src/ui/NeonViews.cpp` (`drawSingle`, `drawPair2`, `drawGrid`, `drawCells`)

**Interfaces:**
- Consumes: `view::directionMark`, `ui::Model::blinkOn` (Task 1).
- Produces: `void neon::directionMark(lgfx::LovyanGFX& g, const BatteryView& b, bool blinkOn, int cx, int top, int w, int h);` — same rule as HUD's; draws a halo first (the same triangle 3 px wider each side and 2 px taller above and below, in the dim shade Neon's other halos use: `blend565(col, kBg, 160)` as in `glowFrame`, see `src/ui/Neon.h`), then the triangle in the battery's Neon colour.

- [ ] **Step 1:** Add the helper.
- [ ] **Step 2:** Call it with the spec's sizes and positions:
  - `drawSingle`: 24 × 20, 10 px right of the big % (its right edge from the width the view already measures), vertically centred on the digits.
  - `drawPair2`: 20 × 16, its right edge 10 px left of the big %'s left edge, vertically centred on the digits.
  - `drawGrid`: 14 × 11, centred between the mini battery and the %; make the mini battery 12 px narrower so the gap fits.
  - `drawCells`: 14 × 11, 8 px after the title, vertically centred on its caps.
- [ ] **Step 3:** `pio test -e native` all pass; `pio run -e core2` no `src/` warnings. No device in this task. Commit: `Neon: charge/discharge mark on every battery screen (BMS-60)`.

---

### Task 4: Classic; demo_sheet several themes; README; flash and check

**Files:**
- Modify: `src/ui/HomeScreen.cpp`, `src/ui/DetailScreen.cpp`, `tools/demo_sheet.py`, `README.md`, `docs/screens/{hud,neon,classic}/*.png`, `docs/designs/{hud,neon}-demo-screens.png`

**Interfaces:**
- Consumes: `view::directionMark`, `ui::Model::blinkOn` (Task 1). Classic draws through `Ui` (friend adapter); pass `m.blinkOn` the way the other Classic screens get the model.

- [ ] **Step 1: Classic cards** (`HomeScreen.cpp`): remove the `flowArrow` after the value line (and the `kArrow` width it reserves); draw the mark left of the right-aligned %, 6 px gap, vertically centred on the % text: 14 × 12 with the big SOC font, 10 × 8 with the smaller ones; the name/SOC fit loop accounts for the mark's width. Colour = the % colour (`socColor`). Same rule (Down only when `blinkOn`). Delete `flowArrow` if nothing else uses it.
- [ ] **Step 2: Classic detail** (`DetailScreen.cpp`): the mark 8 px after the battery name, sized to the name font (about 14 × 12), vertically centred on it.
- [ ] **Step 3: `tools/demo_sheet.py --theme`** accepts a comma-separated list. One serial session: for each theme `demo theme <t>`, then its shots. With more than one theme, `--screens DIR` is required and the PNGs go to `DIR/<theme>/<shot>.png`; no sheet is laid out (lay sheets out afterwards with `--from DIR/<theme>`). One theme behaves exactly as today. Update the docstring and the README tool paragraph.
- [ ] **Step 4: README**: in the screens/header section, describe the mark (▲ charging steady, ▼ discharging blinking, colour = battery colour, all themes).
- [ ] **Step 5: Device check.** Tests and build; flash once; ONE session:
  `.../pilvenv/bin/python tools/demo_sheet.py /dev/cu.usbserial-XXXX --theme hud,neon,classic --only live,demo1,demo2,demo3,demo4,view2,view3,view4,cells --screens /tmp/mark-t4`
  (classic: only the shots it supports — check `THEMES`/the shot list; skip what Classic can't show). View every PNG: marks where the spec puts them, ▼ visible (shots force the blink on), ▲ on charging, none on idle/NO LINK, no collisions (≥ 4 px to text). Fix layout issues, rebuild, reflash and recapture only if something is wrong (each capture is one restart: keep them minimal).
- [ ] **Step 6: References.** Copy the new PNGs over `docs/screens/{hud,neon,classic}/` (same names; don't add the splash or any setup-banner shot) and regenerate the sheets without the device: `tools/demo_sheet.py --from docs/screens/hud docs/designs/hud-demo-screens.png --title "..."` and the same for neon (keep their existing titles). Commit: `Classic mark, multi-theme demo_sheet, README, reference screens (BMS-60)`.

---

### Task 5 (added 2026-12-18, user request, BMS-61): On USB the screen dims and stays dim

Brief kept with the run (`.superpowers/sdd/mark-task-5-brief.md`): `PowerManager::update` yields only On or Dim;
`off_after_s` retired from settings, tests and README (an old line is dropped on the next save with
`Ini::removeKey`); battery behaviour unchanged (30 s idle deep sleep). No device work; it ships in the final flash.
