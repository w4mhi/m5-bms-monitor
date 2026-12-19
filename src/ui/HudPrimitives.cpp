#include <algorithm>
#include <cmath>
#include "ui/Hud.h"

namespace bms::ui::hud {

const Palette& palette() {
  // bg, panel, button, buttonEdge, text, muted, accent, ok (lit toggle, "saved"), warn, alert, stale
  static const Palette p{kBg,   kPanel, kPanel, kCyan, kText, kLabel,
                         kCyan, kCyan,  kAmber, kRed,  kGrey,
                         &fonts::AsciiFont8x16, &fonts::AsciiFont8x16, true};
  return p;
}

uint16_t signalColor(view::Signal s) {
  switch (s) {
    case view::Signal::Good: return kGreen;
    case view::Signal::Fair: return kAmber;
    case view::Signal::Poor: return kRed;
    case view::Signal::None: return kGrey;
  }
  return kGrey;
}

uint16_t bleColor(view::Signal s) { return s == view::Signal::Good ? kBlue : signalColor(s); }

void brackets(lgfx::LovyanGFX& g, int x, int y, int w, int h, uint16_t col, int len) {
  const int r = x + w, b = y + h;
  g.fillRect(x, y, len, 2, col);
  g.fillRect(x, y, 2, len, col);
  g.fillRect(r - len, y, len, 2, col);
  g.fillRect(r - 2, y, 2, len, col);
  g.fillRect(x, b - 2, len, 2, col);
  g.fillRect(x, b - len, 2, len, col);
  g.fillRect(r - len, b - 2, len, 2, col);
  g.fillRect(r - 2, b - len, 2, len, col);
}

void gauge(lgfx::LovyanGFX& g, int cx, int cy, int r, int thick, int socPct, uint16_t col) {
  constexpr float kStart = 135.0f, kSweep = 270.0f, kDegToRad = 3.14159265f / 180.0f;
  const int soc = std::max(0, std::min(100, socPct));
  const float end = kStart + kSweep * static_cast<float>(soc) / 100.0f;
  g.fillArc(cx, cy, r, r - thick, kStart, kStart + kSweep, kCyanDim);
  if (soc > 0) g.fillArc(cx, cy, r, r - thick, kStart, end, col);
  for (int k = 0; k <= 10; k++) {
    const float deg = kStart + 27.0f * static_cast<float>(k);
    const float c = cosf(deg * kDegToRad), s = sinf(deg * kDegToRad);
    const uint16_t tick = soc > 0 && deg <= end ? col : kCyanDim;
    g.drawLine(cx + static_cast<int>(lroundf(c * (r + 3))), cy + static_cast<int>(lroundf(s * (r + 3))),
               cx + static_cast<int>(lroundf(c * (r + 7))), cy + static_cast<int>(lroundf(s * (r + 7))), tick);
  }
}

void degree(lgfx::LovyanGFX& g, int x, int y, uint16_t col) { g.drawCircle(x + 2, y + 2, 2, col); }

}  // namespace bms::ui::hud
