#include "ui/LowBatteryScreen.h"
#include <Arduino.h>

namespace bms::ui {

void showLowBattery(lgfx::LovyanGFX& g, uint32_t ms) {
  const int w = g.width(), h = g.height();
  const bool large = h >= 480;  // the Tab5
  const uint16_t red = g.color565(255, 40, 30);

  // The battery: 50 % of the width, 40 % of the height, its terminal on the right.
  const int bw = w / 2, bh = h * 2 / 5, bx = (w - bw) / 2, by = h / 12;
  const int edge = h / 50, gap = edge;  // outline, and the space between it and the charge
  g.fillScreen(TFT_BLACK);
  g.fillRoundRect(bx, by, bw, bh, edge * 2, TFT_WHITE);
  g.fillRoundRect(bx + edge, by + edge, bw - 2 * edge, bh - 2 * edge, edge, TFT_BLACK);
  g.fillRect(bx + bw, by + bh / 3, edge * 3, bh / 3, TFT_WHITE);

  g.setTextDatum(middle_center);
  g.setTextSize(1);
  g.setFont(large ? static_cast<const lgfx::IFont*>(&fonts::DejaVu72) : &fonts::FreeSansBold24pt7b);
  g.setTextColor(red);
  g.drawString("Battery low", w / 2, h * 64 / 100);
  g.setFont(large ? static_cast<const lgfx::IFont*>(&fonts::DejaVu72) : &fonts::FreeSansBold18pt7b);
  g.setTextColor(TFT_WHITE);
  g.drawString("Plug me in", w / 2, h * 83 / 100);

  // The charge runs out from right to left, again and again. Only the strip that empties is drawn, then the "!".
  const int cx = bx + edge + gap, cy = by + edge + gap, cw = bw - 2 * (edge + gap), ch = bh - 2 * (edge + gap);
  const int markW = bh / 9, markH = bh * 6 / 10, markX = (w - markW) / 2, markY = by + (bh - markH) / 2;
  const auto mark = [&] {
    g.fillRoundRect(markX, markY, markW, markH * 7 / 10, markW / 3, TFT_WHITE);
    g.fillRoundRect(markX, markY + markH - markW, markW, markW, markW / 3, TFT_WHITE);
  };
  constexpr uint32_t kDrainMs = 1700;  // the last 300 ms of it are empty
  int level = 0;
  for (const uint32_t start = millis(); millis() - start < ms;) {
    const uint32_t t = (millis() - start) % kDrainMs;
    const int now = t >= kDrainMs - 300 ? 0 : cw - static_cast<int>(cw * t / (kDrainMs - 300));
    if (now != level) {
      g.startWrite();
      if (now > level) g.fillRect(cx + level, cy, now - level, ch, red);
      else g.fillRect(cx + now, cy, level - now, ch, TFT_BLACK);
      mark();
      g.endWrite();
      level = now;
    }
    delay(20);
  }
}

}  // namespace bms::ui
