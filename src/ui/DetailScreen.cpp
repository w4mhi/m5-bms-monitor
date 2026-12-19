#include <M5Unified.h>
#include <algorithm>
#include "core/TextFormat.h"
#include "core/ViewMath.h"
#include "ui/Ui.h"

namespace bms::ui {

void Ui::drawDetail(const Model& m) {
  lgfx::LovyanGFX& c = *gfx_;
  const int idx = view::shownBattery(m.view, static_cast<int>(m.batteries.size()));
  if (idx < 0) return;
  const BatteryView& b = m.batteries[idx];
  const TempUnit unit = unitOf(m);
  const BatteryReading& r = b.reading;
  const auto t = [&](int i) { return view::toUnit(r.temps_c[i], unit); };
  const char u = view::unitLetter(unit);

  // Name, then the direction mark 8 px after it, 14 x 12 and centred on its caps, in the SOC's colour. A long name is
  // cut to keep the mark (its room is kept also while ▼ blinks off) 8 px clear of the age on the right.
  const std::string age = b.hasReading ? ageText(b.ageS) : "no reading";
  c.setFont(&fonts::Font2);
  const int ageW = c.textWidth(age.c_str());
  constexpr int kMarkW = 14, kMarkH = 12, kMarkGap = 8;
  const bool marked = markOf(b) != view::Mark::None;
  const int room = c.width() - 6 - ageW - 8 - 6 - (marked ? kMarkGap + kMarkW : 0);
  c.setFont(&fonts::FreeSansBold9pt7b);
  const std::string name = fitText(b.entry.name, room, [&](const std::string& s) { return c.textWidth(s.c_str()); });
  c.setTextDatum(top_left);
  c.setTextColor(theme::kText);
  c.drawString(name.c_str(), 6, kTop + 2);
  directionMark(b, m.blinkOn, 6 + c.textWidth(name.c_str()) + kMarkGap + kMarkW / 2,
                markTopOnDigits(fonts::FreeSansBold9pt7b, kTop + 2, kMarkH), kMarkW, kMarkH,
                socColor(r.soc_pct, b.stale));
  c.setFont(&fonts::Font2);
  c.setTextColor(theme::kMuted);
  c.drawString(b.entry.mac.c_str(), 6, kTop + 22);
  c.setTextDatum(top_right);
  c.drawString(age.c_str(), c.width() - 6, kTop + 4);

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
        {"Capacity", fmt("%.1f / %.1f Ah", r.remaining_ah, r.full_ah)},
        {"Cycles", fmt("%u", r.cycles)},
        {"Temps", fmt("%d %d %d %d %c", t(0), t(1), t(2), t(3), u)},
        {"Amb/MOS", fmt("%d / %d %c", t(4), t(5), u)},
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
    drawCellBars(184, kTop + 42, 130, 96, r);
  }

  if (b.alerts.any() || b.stale) {
    // Labels that fit the left column (above the Remove button), then "+N more".
    std::vector<const char*> labels;
    if (b.stale && !b.alerts.isActive(AlertKind::NoReply)) labels.push_back(alertLabel(AlertKind::NoReply));
    for (size_t k = 0; k < kAlertKinds; k++)
      if (b.alerts.active[k]) labels.push_back(alertLabel(static_cast<AlertKind>(k)));
    c.setFont(&fonts::Font2);
    c.setTextDatum(top_left);
    c.setTextColor(theme::kAlert);
    const int maxW = 184 - 6 - 6;
    std::string shown;
    for (size_t k = 0; k < labels.size(); k++) {
      const std::string next = shown + (shown.empty() ? "" : ", ") + labels[k];
      const std::string more = k + 1 < labels.size() ? fmt(", +%u more", static_cast<unsigned>(labels.size() - k - 1)) : "";
      if (c.textWidth((next + more).c_str()) > maxW && !shown.empty()) {
        shown += fmt(", +%u more", static_cast<unsigned>(labels.size() - k));
        break;
      }
      shown = next;
    }
    c.drawString(shown.c_str(), 6, c.height() - 34);
  }
  if (!m.demo)
    button(184, c.height() - 36, 130, 32, m.confirmRemove ? "Tap to confirm" : "Remove", Action::RemoveBattery, idx,
           m.confirmRemove ? theme::kAlert : theme::kButton);
}

void Ui::drawCellBars(int x, int y, int w, int h, const BatteryReading& r) {
  lgfx::LovyanGFX& c = *gfx_;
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
