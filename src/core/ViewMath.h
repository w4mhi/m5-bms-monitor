#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "AlertEngine.h"
#include "BatteryReading.h"
#include "Settings.h"

namespace bms::view {

constexpr float kFlowThresholdA = 0.10f;
constexpr int kMaxEstimateMin = 99 * 60 + 59;  // above this an estimate shows ">99h"

enum class Flow : uint8_t { Charging, Discharging, Idle };
Flow flow(float current_a);

// The large charge/discharge mark beside a battery's %: Up while charging, Down while discharging (it blinks), None
// when idle, stale or without a reading.
enum class Mark : uint8_t { None, Up, Down };
Mark directionMark(bool hasReading, bool stale, float current_a);
// Blink phase of Down marks: shown in even seconds.
bool blinkOn(uint32_t ms);
// Whether a mark is drawn this frame: Up always, Down only when blinkOn, None never. Layout keeps a mark's room
// whenever it is not None, also while Down blinks off.
bool markShown(Mark m, bool blinkOn);
// True when nowMs is in a later second than lastMs: the app redraws once per second on these changes.
bool secondChanged(uint32_t lastMs, uint32_t nowMs);

// What a battery panel shows. Priority: Waiting (no reading yet, not failing), NO REPLY alert,
// Stale (last poll failed), other alerts, then the current flow.
enum class Look : uint8_t { Waiting, Stale, Alert, Charging, Discharging, Idle };
Look look(bool hasReading, bool stale, const AlertState& alerts, float current_a);

// Upper-case state text without its glyph (the theme draws ▲ ▼ ■ !):
// WAITING, NO LINK, CHG, DIS, IDLE; alerts: NO REPLY, LOW, CELL, TEMP.
const char* lookLabel(Look l, const AlertState& alerts);
// Neon pill words: CHARGING, DISCHARGING, otherwise lookLabel (IDLE, NO LINK, WAITING, the alert labels).
std::string stateWord(Look l, const AlertState& alerts);

struct Estimate {
  enum class Kind : uint8_t { Full, Left, Idle, Unknown };
  Kind kind = Kind::Unknown;
  int minutes = 0;  // Full/Left only; kMaxEstimateMin + 1 means ">99h"
};
Estimate estimate(const BatteryReading& r);
std::string durationText(int minutes, bool compact);  // "3h 05m" / "3h05m" / ">99h"
std::string estimateText(const Estimate& e);           // "FULL IN 3h 05m", "FULL" (0 min), "LEFT 6h 10m", "IDLE", "--"
std::string estimateShort(const Estimate& e);          // "3h05m", "FULL", "IDLE", "--"
std::string clockText(const Estimate& e);              // "03:05", "FULL", "IDLE", "--", ">99h" (single-view big time)
// Single-view pill: stateWord, then " · " and the upper-case estimate (charging/discharging with a known
// estimate) or the age of a stale reading ("12 MIN AGO", or "NO READING" without one). UTF-8 middle dot.
std::string pillText(Look l, const AlertState& alerts, const Estimate& e, uint32_t ageS, bool hasReading);

std::string netText(const std::vector<float>& freshPowersW);  // "NET -32.0 W", "NET --"

// A battery's values as text, "--" each without a reading: volts "13.28", signed amps "+4.20" (never "-0.00"),
// unsigned watts "55.8", and the shown temperature (shownTempC, in unit u) "27".
struct Readout {
  std::string volts, amps, watts, temp;
};
Readout readout(const BatteryReading& r, bool hasReading, TempUnit u, bool tempAlert);

int hottestC(const BatteryReading& r);  // max of T1..T4
// The temperature the HUD shows: T1..T4, or while the TEMP alert is active the hottest of all six sensors
// (the alert looks at every sensor, so a hot MOSFET must show).
int shownTempC(const BatteryReading& r, bool tempAlert);
int toUnit(int celsius, TempUnit u);    // °F rounded to the nearest degree
char unitLetter(TempUnit u);            // 'C' or 'F'

enum class Signal : uint8_t { None, Good, Fair, Poor };
Signal wifiSignal(int rssi);  // >= -60 good, >= -72 fair, else poor; 0 or positive = none
Signal bleSignal(int rssi);   // >= -75 good, >= -88 fair, else poor; 0 or positive = none

constexpr int kSocGoodPct = 50;
// A battery's colour on the same green/amber/red scale: Good at kSocGoodPct and up, Fair below it, Poor on any
// alert (SOC below the SOC-low limit raises one), None while waiting or stale.
Signal socLevel(Look l, int socPct);

constexpr int kDeviceBatteryLowPct = 20;
// The Core2's own battery in the header: Good at kSocGoodPct and up, Fair from kDeviceBatteryLowPct, Poor below,
// None when unknown (pct < 0).
Signal deviceBatteryLevel(int pct);
std::string deviceBatteryText(int pct);  // "87%", or "--" when unknown (pct < 0)

int litSegments(int socPct, int segments);  // 0 -> 0, 1..99 -> at least 1, >= 100 -> all
constexpr int kBatterySegments = 10;  // segments of the Neon battery icon
// The segment that pulses on a charging battery: the first unlit one. -1 when there is no fresh reading, it is not
// charging (view::flow) or every segment is lit (nothing to animate).
int pulseSegment(bool hasReading, bool stale, float current_a, int socPct, int segments);
int viewCount(int batteries);               // 1 when <= 1 battery (the overview is the single view)
// The battery view `view` shows: view - 1 for a battery view, -1 for the overview. With one battery the overview is
// that battery's view (0); an out-of-range view is -1, the overview it is drawn as.
int shownBattery(int view, int batteries);
int nextView(int view, int batteries);      // wraps; an out-of-range view goes to 0
int prevView(int view, int batteries);

constexpr uint32_t kPulsePeriodMs = 1000;
int pulseLevel(uint32_t ms);  // triangle wave 0..255..0 over kPulsePeriodMs
// hasSprite: without the off-screen sprite, frames draw straight to the display and pulsing would flicker.
bool shouldAnimate(bool themeAnimates, bool onUsb, bool screenFull, bool onBatteryView, bool visibleCharging, bool hasSprite);
// Model::pulse for a frame: a `demo pulse` level (demoLevel 0..255; -1 = none) always; else -1, Neon's resting
// level, when not animating or when frozen (`shot`, so captures do not depend on the moment); else pulseLevel(ms).
int framePulse(int demoLevel, bool animating, bool frozen, uint32_t ms);

// What a frame shows, for pulseOnlyFrame: the screen (a ui::Screen), the view, the cells page and the theme.
// The default is no frame yet.
struct Shown {
  int screen = -1;
  int view = 0;
  bool cellsPage = false;
  ThemeId theme = ThemeId::Hud;
};
bool operator==(const Shown& a, const Shown& b);
// Whether a due frame may be pulse-only, with just the pulsing cells redrawn and pushed, instead of a full frame.
// That needs animating, a last full frame that recorded such cells (hasPulseCells) and showed the same screen, view
// and theme (last == now), nothing marked dirty since (input, new data, a console command), and still the second of
// that frame (lastFullMs, its start): the clock, the ages and the ▼ blink change only on a new second.
bool pulseOnlyFrame(bool animating, bool dirty, bool hasPulseCells, const Shown& last, const Shown& now,
                    uint32_t lastFullMs, uint32_t nowMs);

constexpr uint32_t kSplashMinMs = 2000;
// Time the startup screen must still stay up: minMs after shownAtMs, 0 once that has passed. Wrap-safe.
uint32_t splashRemainingMs(uint32_t shownAtMs, uint32_t nowMs, uint32_t minMs);

}  // namespace bms::view
