#include <M5Unified.h>
#include <algorithm>
#include "core/TextFormat.h"
#include "core/ViewMath.h"
#include "ui/Ui.h"

namespace bms::ui {

void Ui::drawHome(const Model& m) {
  lgfx::LovyanGFX& c = *gfx_;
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
  const TempUnit unit = unitOf(m);
  const int gap = 4;
  for (int i = 0; i < n; i++) {
    int x, y, w, h;
    if (n == 2) {
      x = gap; w = W - 2 * gap; h = (H - 2 * gap) / 2; y = kTop + i * (h + gap);
    } else {
      w = (W - 3 * gap) / 2; h = (H - 2 * gap) / 2;
      x = gap + (i % 2) * (w + gap); y = kTop + (i / 2) * (h + gap);
    }
    drawCard(x, y, w, h, m.batteries[i], i, unit, m.blinkOn);
  }
}

void Ui::drawCard(int x, int y, int w, int h, const BatteryView& b, int index, TempUnit unit, bool blinkOn) {
  lgfx::LovyanGFX& c = *gfx_;
  const bool alert = b.alerts.any();
  const bool big = h > 150;  // never true today: cards are (H - 2 * gap) / 2 = 104 px tall for 1-4 batteries
  const bool wide = w > 200;
  const uint16_t border = alert ? theme::kAlert : (b.stale ? theme::kStale : theme::kPanel);
  c.fillRoundRect(x, y, w, h, 8, theme::kPanel);
  c.drawRoundRect(x, y, w, h, 8, border);
  if (alert) c.drawRoundRect(x + 1, y + 1, w - 2, h - 2, 7, border);
  addHit(x, y, w, h, Action::OpenDetail, index);

  const bool noReply = b.stale || b.alerts.isActive(AlertKind::NoReply);
  const std::string name = b.entry.name;
  const lgfx::IFont* nameFonts[] = {&fonts::FreeSansBold9pt7b, &fonts::FreeSans9pt7b, &fonts::Font2};
  c.setTextDatum(top_left);
  c.setTextColor(theme::kText);
  if (!b.hasReading) {
    fitFont(c, nameFonts, 3, name.c_str(), w - 16);
    c.drawString(name.c_str(), x + 8, y + 6);
    c.setFont(&fonts::FreeSans9pt7b);
    c.setTextColor(theme::kMuted);
    c.drawString(noReply ? "No reply" : "Waiting...", x + 8, y + 32);
    return;
  }

  const BatteryReading& r = b.reading;
  const uint16_t socCol = socColor(r.soc_pct, b.stale);
  const std::string soc = fmt("%u%%", r.soc_pct);
  // Name left; SOC right, with the direction mark 6 px left of it, centred on its digits (14 x 12 beside the largest
  // SOC font in use, 10 x 8 beside the smaller ones) and in its colour. The mark's room is kept whenever the battery has one, also
  // while ▼ blinks off. The SOC font shrinks, then the name font, until the name fits 12 px clear of the SOC, or 8 px
  // clear of the mark.
  const lgfx::GFXfont* socFonts[] = {big ? &fonts::FreeSansBold24pt7b : &fonts::FreeSansBold12pt7b,
                                     &fonts::FreeSansBold12pt7b, &fonts::FreeSansBold9pt7b};
  const bool marked = markOf(b) != view::Mark::None;
  constexpr int kMarkGap = 6;
  const size_t largest = big ? 0 : 1;  // the first SOC font tried: 24 pt on a tall card, else 12 pt
  const auto bigMark = [&](size_t k) { return k == largest; };
  const auto nameRoom = [&](size_t k) {  // the name's widest beside SOC font k
    c.setFont(socFonts[k]);
    return w - 16 - c.textWidth(soc.c_str()) - (marked ? kMarkGap + (bigMark(k) ? 14 : 10) + 8 : 12);
  };
  const auto drawSoc = [&](size_t k) {
    c.setFont(socFonts[k]);
    c.setTextDatum(top_right);
    c.setTextColor(socCol);
    c.drawString(soc.c_str(), x + w - 8, y + 4);
    const int mw = bigMark(k) ? 14 : 10, mh = bigMark(k) ? 12 : 8;
    const int markLeft = x + w - 8 - c.textWidth(soc.c_str()) - kMarkGap - mw;
    directionMark(b, blinkOn, markLeft + mw / 2, markTopOnDigits(*socFonts[k], y + 4, mh), mw, mh, socCol);
  };
  bool placed = false;
  for (size_t nf = 0; nf < 3 && !placed; nf++) {
    for (size_t k = largest; k < 3 && !placed; k++) {
      const int room = nameRoom(k);
      c.setFont(nameFonts[nf]);
      if (c.textWidth(name.c_str()) > room) continue;
      c.setTextDatum(top_left);
      c.setTextColor(theme::kText);
      c.drawString(name.c_str(), x + 8, y + 6);
      drawSoc(k);
      placed = true;
    }
  }
  if (!placed) {  // nothing fits: smallest fonts, name cut short
    const int avail = nameRoom(2);
    c.setFont(nameFonts[2]);
    // The loop above found the name wider than avail in this font, so fitText cuts it.
    const std::string cut = fitText(name, avail, [&](const std::string& s) { return c.textWidth(s.c_str()); });
    c.setTextDatum(top_left);
    c.setTextColor(theme::kText);
    c.drawString(cut.c_str(), x + 8, y + 6);
    drawSoc(2);
  }

  const int barY = y + (big ? 58 : 30);
  const int barW = w - 16;
  const int pct = std::min<int>(100, r.soc_pct);
  c.fillRoundRect(x + 8, barY, barW, 8, 3, theme::kBg);
  if (pct > 0) c.fillRoundRect(x + 8, barY, std::max(6, barW * pct / 100), 8, 3, socCol);

  c.setTextDatum(top_left);
  c.setTextColor(b.stale ? theme::kMuted : theme::kText);
  const int lineH = big ? 30 : 20;
  const lgfx::IFont* lineFonts[] = {big ? static_cast<const lgfx::IFont*>(&fonts::FreeSansBold12pt7b) : &fonts::FreeSans9pt7b,
                                    &fonts::FreeSans9pt7b, &fonts::Font2};
  int ty = barY + 14;
  auto drawLine = [&](const std::string& line) {
    fitFont(c, lineFonts, 3, line.c_str(), w - 16);
    c.drawString(line.c_str(), x + 8, ty);
    ty += lineH;
  };
  if (wide) {
    drawLine(fmt("%.2f V   %.2f A   %.0f W", r.voltage_v, r.current_a, r.power_w));
  } else {
    fitFont(c, lineFonts, 3, "00.00 V", w - 16);
    c.drawString(fmt("%.2f V", r.voltage_v).c_str(), x + 8, ty);
    ty += lineH;
    drawLine(fmt("%.1f A  %.0f W", r.current_a, r.power_w));
  }
  if (big && r.cell_count) {
    c.setFont(&fonts::FreeSans9pt7b);
    c.setTextColor(theme::kMuted);
    c.drawString(fmt("Cells %.3f-%.3f V (%u mV)   %d %c", r.cellMinMv() / 1000.0f, r.cellMaxMv() / 1000.0f,
                     r.cellSpreadMv(), view::toUnit(r.maxTempC(), unit), view::unitLetter(unit))
                     .c_str(),
                 x + 8, ty);
  }

  c.setFont(&fonts::Font2);
  if (noReply || alert) {
    c.setTextDatum(bottom_left);
    c.setTextColor(theme::kAlert);
    c.drawString(alertLabel(noReply ? AlertKind::NoReply : b.alerts.firstActive()), x + 8, y + h - 6);
  }
  c.setTextDatum(bottom_right);
  c.setTextColor(theme::kMuted);
  c.drawString(ageText(b.ageS).c_str(), x + w - 8, y + h - 6);
}

}  // namespace bms::ui
