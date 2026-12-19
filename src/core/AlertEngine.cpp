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
