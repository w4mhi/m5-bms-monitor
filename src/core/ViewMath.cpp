#include "ViewMath.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include "core/TextFormat.h"

namespace bms::view {

Flow flow(float a) {
  if (a >= kFlowThresholdA) return Flow::Charging;
  if (a <= -kFlowThresholdA) return Flow::Discharging;
  return Flow::Idle;
}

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

bool markShown(Mark m, bool blinkOn) { return m == Mark::Up || (m == Mark::Down && blinkOn); }

Look look(bool hasReading, bool stale, const AlertState& alerts, float current_a) {
  if (!hasReading && !stale) return Look::Waiting;
  if (alerts.isActive(AlertKind::NoReply)) return Look::Alert;
  if (stale || !hasReading) return Look::Stale;
  if (alerts.any()) return Look::Alert;
  switch (flow(current_a)) {
    case Flow::Charging: return Look::Charging;
    case Flow::Discharging: return Look::Discharging;
    default: return Look::Idle;
  }
}

const char* lookLabel(Look l, const AlertState& a) {
  switch (l) {
    case Look::Waiting: return "WAITING";
    case Look::Stale: return "NO LINK";
    case Look::Charging: return "CHG";
    case Look::Discharging: return "DIS";
    case Look::Idle: return "IDLE";
    case Look::Alert:
      if (a.isActive(AlertKind::NoReply)) return "NO REPLY";
      if (a.isActive(AlertKind::SocLow)) return "LOW";
      if (a.isActive(AlertKind::CellLow) || a.isActive(AlertKind::CellHigh) || a.isActive(AlertKind::CellSpread))
        return "CELL";
      if (a.isActive(AlertKind::TempHigh)) return "TEMP";
      return "ALERT";
  }
  return "";
}

static std::string upperAscii(std::string s) {
  for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  return s;
}

std::string stateWord(Look l, const AlertState& a) {
  switch (l) {
    case Look::Charging: return "CHARGING";
    case Look::Discharging: return "DISCHARGING";
    default: return lookLabel(l, a);
  }
}

Estimate estimate(const BatteryReading& r) {
  const Flow f = flow(r.current_a);
  if (f == Flow::Idle) return {Estimate::Kind::Idle, 0};
  if (r.full_ah <= 0) return {Estimate::Kind::Unknown, 0};
  const float ah = f == Flow::Charging ? r.full_ah - r.remaining_ah : r.remaining_ah;
  const float hours = std::max(0.0f, ah) / std::fabs(r.current_a);
  const long minutes = std::lround(hours * 60.0f);
  return {f == Flow::Charging ? Estimate::Kind::Full : Estimate::Kind::Left,
          static_cast<int>(std::min<long>(minutes, kMaxEstimateMin + 1))};
}

std::string durationText(int minutes, bool compact) {
  if (minutes > kMaxEstimateMin) return ">99h";
  char b[16];
  std::snprintf(b, sizeof b, compact ? "%dh%02dm" : "%dh %02dm", minutes / 60, minutes % 60);
  return b;
}

// Full but still taking current: a "0h 00m" countdown would read as a fault.
static bool alreadyFull(const Estimate& e) { return e.kind == Estimate::Kind::Full && e.minutes == 0; }

std::string estimateText(const Estimate& e) {
  if (alreadyFull(e)) return "FULL";
  switch (e.kind) {
    case Estimate::Kind::Full: return "FULL IN " + durationText(e.minutes, false);
    case Estimate::Kind::Left: return "LEFT " + durationText(e.minutes, false);
    case Estimate::Kind::Idle: return "IDLE";
    default: return "--";
  }
}

std::string estimateShort(const Estimate& e) {
  if (alreadyFull(e)) return "FULL";
  switch (e.kind) {
    case Estimate::Kind::Full:
    case Estimate::Kind::Left: return durationText(e.minutes, true);
    case Estimate::Kind::Idle: return "IDLE";
    default: return "--";
  }
}

std::string clockText(const Estimate& e) {
  if (alreadyFull(e)) return "FULL";
  if (e.kind == Estimate::Kind::Idle) return "IDLE";
  if (e.kind == Estimate::Kind::Unknown) return "--";
  if (e.minutes > kMaxEstimateMin) return ">99h";
  char b[16];
  std::snprintf(b, sizeof b, "%02d:%02d", e.minutes / 60, e.minutes % 60);
  return b;
}

std::string pillText(Look l, const AlertState& a, const Estimate& e, uint32_t ageS, bool hasReading) {
  static const char* const kDot = " \xC2\xB7 ";
  const std::string w = stateWord(l, a);
  switch (l) {
    case Look::Charging:
    case Look::Discharging:
      if (e.kind != Estimate::Kind::Full && e.kind != Estimate::Kind::Left) return w;
      return w + kDot + upperAscii(estimateText(e));
    case Look::Stale: return w + kDot + (hasReading ? upperAscii(ageText(ageS)) : std::string("NO READING"));
    default: return w;
  }
}

std::string netText(const std::vector<float>& p) {
  if (p.empty()) return "NET --";
  float sum = 0;
  for (float w : p) sum += w;
  if (std::fabs(sum) < 0.05f) sum = 0.0f;
  char b[24];
  std::snprintf(b, sizeof b, "NET %+.1f W", sum);
  return b;
}

Readout readout(const BatteryReading& r, bool hasReading, TempUnit u, bool tempAlert) {
  if (!hasReading) return {"--", "--", "--", "--"};
  char v[48], a[48], w[48];  // room for any float in these formats
  std::snprintf(v, sizeof v, "%.2f", r.voltage_v);
  std::snprintf(a, sizeof a, "%+.2f", std::fabs(r.current_a) < 0.005f ? 0.0f : r.current_a);
  std::snprintf(w, sizeof w, "%.1f", std::fabs(r.power_w));
  return {v, a, w, std::to_string(toUnit(shownTempC(r, tempAlert), u))};
}

int hottestC(const BatteryReading& r) {
  int m = r.temps_c[0];
  for (int i = 1; i < 4; i++) m = std::max<int>(m, r.temps_c[i]);
  return m;
}

int shownTempC(const BatteryReading& r, bool tempAlert) { return tempAlert ? r.maxTempC() : hottestC(r); }

int toUnit(int c, TempUnit u) {
  if (u == TempUnit::C) return c;
  return static_cast<int>(std::lround(c * 9.0 / 5.0 + 32.0));
}

char unitLetter(TempUnit u) { return u == TempUnit::F ? 'F' : 'C'; }

static Signal band(int rssi, int good, int fair) {
  if (rssi >= 0) return Signal::None;
  if (rssi >= good) return Signal::Good;
  if (rssi >= fair) return Signal::Fair;
  return Signal::Poor;
}
Signal wifiSignal(int rssi) { return band(rssi, -60, -72); }
Signal bleSignal(int rssi) { return band(rssi, -75, -88); }

Signal socLevel(Look l, int socPct) {
  switch (l) {
    case Look::Waiting:
    case Look::Stale: return Signal::None;
    case Look::Alert: return Signal::Poor;
    default: return socPct >= kSocGoodPct ? Signal::Good : Signal::Fair;
  }
}

Signal deviceBatteryLevel(int pct) {
  if (pct < 0) return Signal::None;
  if (pct >= kSocGoodPct) return Signal::Good;
  if (pct >= kDeviceBatteryLowPct) return Signal::Fair;
  return Signal::Poor;
}

std::string deviceBatteryText(int pct) { return pct < 0 ? std::string("--") : std::to_string(pct) + "%"; }

int litSegments(int soc, int n) {
  if (soc <= 0) return 0;
  if (soc >= 100) return n;
  return std::max(1, soc * n / 100);
}

int pulseSegment(bool hasReading, bool stale, float current_a, int soc, int n) {
  if (!hasReading || stale || flow(current_a) != Flow::Charging) return -1;
  const int lit = litSegments(soc, n);
  return lit < n ? lit : -1;
}

int viewCount(int batteries) { return batteries <= 1 ? 1 : batteries + 1; }

int shownBattery(int view, int batteries) {
  if (batteries == 1) return 0;
  return view >= 1 && view <= batteries ? view - 1 : -1;
}

int nextView(int v, int batteries) {
  const int n = viewCount(batteries);
  if (v < 0 || v >= n) v = 0;
  return (v + 1) % n;
}

int prevView(int v, int batteries) {
  const int n = viewCount(batteries);
  if (v < 0 || v >= n) v = 0;
  return (v - 1 + n) % n;
}

}  // namespace bms::view

namespace bms::view {

int pulseLevel(uint32_t ms) {
  const uint32_t half = kPulsePeriodMs / 2;
  const uint32_t t = ms % kPulsePeriodMs;
  const uint32_t up = t <= half ? t : kPulsePeriodMs - t;
  return static_cast<int>(up * 255 / half);
}

bool shouldAnimate(bool themeAnimates, bool onUsb, bool screenFull, bool onBatteryView, bool visibleCharging, bool hasSprite) {
  return themeAnimates && onUsb && screenFull && onBatteryView && visibleCharging && hasSprite;
}

int framePulse(int demoLevel, bool animating, bool frozen, uint32_t ms) {
  if (demoLevel >= 0) return demoLevel;
  return animating && !frozen ? pulseLevel(ms) : -1;
}

bool operator==(const Shown& a, const Shown& b) {
  return a.screen == b.screen && a.view == b.view && a.cellsPage == b.cellsPage && a.theme == b.theme;
}

bool pulseOnlyFrame(bool animating, bool dirty, bool hasPulseCells, const Shown& last, const Shown& now,
                    uint32_t lastFullMs, uint32_t nowMs) {
  return animating && !dirty && hasPulseCells && last == now && !secondChanged(lastFullMs, nowMs);
}

uint32_t splashRemainingMs(uint32_t shownAtMs, uint32_t nowMs, uint32_t minMs) {
  const uint32_t elapsed = nowMs - shownAtMs;
  return elapsed >= minMs ? 0 : minMs - elapsed;
}

}  // namespace bms::view
