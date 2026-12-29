#include <M5Unified.h>
#include <algorithm>
#include "core/TextFormat.h"
#include "ui/Ui.h"

namespace bms::ui {

void Ui::drawPair(const Model& m) {
  lgfx::LovyanGFX& c = *gfx_;
  const int W = c.width();
  const int paired = m.settings ? static_cast<int>(m.settings->batteries.size()) : 0;
  button(4, top_ + 2, 100, 30, "Scan", Action::StartScan);
  button(110, top_ + 2, 100, 30, m.showAll ? "ECO only" : "Show all", Action::ToggleShowAll);
  const bool full = paired >= kMaxBatteries;
  c.setTextDatum(middle_right);
  const lgfx::IFont* smallFonts[] = {&fonts::Font2, &fonts::Font0};
  const int colW = W - 216 - 4;  // space right of the buttons
  if (full) {  // two short lines so the hint fits beside the buttons
    c.setTextColor(pal_->warn);
    fitFont(c, smallFonts, 2, fmt("%d/%d paired", paired, kMaxBatteries).c_str(), colW);
    c.drawString(fmt("%d/%d paired", paired, kMaxBatteries).c_str(), W - 6, top_ + 8);
    fitFont(c, smallFonts, 2, "remove one first", colW);
    c.drawString("remove one first", W - 6, top_ + 26);
  } else {
    c.setFont(&fonts::Font2);
    c.setTextColor(pal_->muted);
    c.drawString(fmt("%d/%d paired", paired, kMaxBatteries).c_str(), W - 6, top_ + 17);
  }

  int y = top_ + 38;
  c.setTextDatum(top_left);
  const auto twoLines = [&](const std::string& a, const std::string& b) {  // one, where it fits
    const std::string all = a + " " + b;
    if (c.textWidth(all.c_str()) <= W - 16) {
      c.drawString(all.c_str(), 8, y + 10);
      return;
    }
    c.drawString(a.c_str(), 8, y + 10);
    c.drawString(b.c_str(), 8, y + 34);
  };
  if (!m.scanned) {
    c.setFont(pal_->label);
    twoLines("Tap Scan to look", "for batteries nearby.");
    return;
  }
  if (m.found.empty()) {
    c.setFont(pal_->label);
    twoLines("Nothing found.", "Is the battery in range?");
    return;
  }
  const int rowH = 30;
  const int pitch = 32;
  const int maxRows = (bottom_ - y - 18) / pitch;  // keeps room for the overflow line
  const size_t shown = std::min(m.found.size(), static_cast<size_t>(maxRows));
  for (size_t i = 0; i < shown; i++) {
    const FoundDevice& f = m.found[i];
    const bool saved = m.settings && m.settings->findBattery(f.mac) >= 0;
    const int mid = y + (rowH) / 2;
    if (pal_->squareButtons) c.fillRect(4, y, W - 8, rowH, pal_->panel);
    else c.fillRoundRect(4, y, W - 8, rowH, 5, pal_->panel);
    // right column first so the name can be cut to the space left of the MAC
    c.setFont(&fonts::Font2);
    c.setTextDatum(middle_right);
    c.setTextColor(saved ? pal_->ok : (full ? pal_->stale : pal_->text));
    c.drawString(saved ? "saved" : fmt("%d dBm", f.rssi).c_str(), W - 10, mid);
    c.setTextDatum(middle_left);
    c.setTextColor(pal_->muted);
    c.drawString(f.mac.c_str(), 112, mid);
    c.setFont(pal_->labelBold);
    c.setTextColor(saved ? pal_->text : (full ? pal_->stale : (f.eco ? pal_->text : pal_->muted)));
    const std::string name = fitText(f.name.empty() ? "(no name)" : f.name, 98,
                                     [&](const std::string& s) { return c.textWidth(s.c_str()); });
    c.drawString(name.c_str(), 10, mid);
    if (!saved && !full) addHit(4, y, W - 8, pitch, Action::AddFound, static_cast<int>(i));
    y += pitch;
  }
  if (shown < m.found.size()) {
    c.setFont(&fonts::Font2);
    c.setTextColor(pal_->muted);
    c.setTextDatum(middle_left);
    c.drawString(fmt("+%d more (weaker signal)", static_cast<int>(m.found.size() - shown)).c_str(), 10, y + 8);
  }
}

}  // namespace bms::ui
