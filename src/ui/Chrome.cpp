#include "ui/Chrome.h"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <vector>
#include "core/TextFormat.h"
#include "ui/SetupScreen.h"
#include "ui/Ui.h"

namespace bms::ui::chrome {

namespace {

constexpr int kMid = 9;       // header text mid-y
constexpr int kRight = 316;   // the header's right side ends here
constexpr int kBarMid = 231;  // button bar text mid-y

int textTop(lgfx::LovyanGFX& g, int mid) { return mid - g.fontHeight() / 2; }

uint16_t levelColor(const ChromeStyle& st, view::Signal s) {
  switch (s) {
    case view::Signal::Good: return st.green;
    case view::Signal::Fair: return st.amber;
    case view::Signal::Poor: return st.red;
    case view::Signal::None: break;
  }
  return st.grey;
}

// Three arcs on the bottom middle of a 12x9 box.
void wifiIcon(lgfx::LovyanGFX& g, int x, uint16_t col) {
  const int cx = x + 6, cy = kMid + 4;
  g.fillArc(cx, cy, 8, 7, 225, 315, col);
  g.fillArc(cx, cy, 5, 4, 225, 315, col);
  g.fillRect(cx - 1, cy - 1, 2, 2, col);
}

// 6x10 lightning bolt from two triangles.
void bolt(lgfx::LovyanGFX& g, int x, uint16_t col) {
  const int y = kMid - 5;
  g.fillTriangle(x + 5, y, x, y + 6, x + 3, y + 6, col);
  g.fillTriangle(x + 2, y + 4, x + 6, y + 4, x + 1, y + 10, col);
}

// 16x8 outline with a nub, filled to the level, then the percentage. Returns the right edge.
int deviceBattery(lgfx::LovyanGFX& g, int x, int top, const StatusView& s, const ChromeStyle& st) {
  if (s.onUsb) {
    bolt(g, x, st.accent);
    x += 9;
  }
  const bool known = s.deviceBatteryPct >= 0;  // -1: the power chip read failed
  const int pct = std::min(s.deviceBatteryPct, 100);
  const view::Signal level = view::deviceBatteryLevel(s.deviceBatteryPct);
  const uint16_t col = level == view::Signal::None ? st.label : levelColor(st, level);
  const int y = kMid - 4;
  g.drawRect(x, y, 16, 8, col);
  g.fillRect(x + 16, y + 2, 2, 4, col);
  if (known) g.fillRect(x + 2, y + 2, (12 * pct + 50) / 100, 4, col);
  x += 21;
  g.setTextColor(col);
  return x + spaced(g, view::deviceBatteryText(pct).c_str(), x, top, 0);
}

// Letter spacing (1, then 0) that fits `text` in `avail` px, or -1.
int fitSpacing(lgfx::LovyanGFX& g, const std::string& text, int avail) {
  for (int extra = 1; extra >= 0; extra--)
    if (spacedWidth(g, text.c_str(), extra) <= avail) return extra;
  return -1;
}

void rightText(lgfx::LovyanGFX& g, const std::string& text, int extra, int top, uint16_t col) {
  g.setTextColor(col);
  spaced(g, text.c_str(), kRight - spacedWidth(g, text.c_str(), extra), top, extra);
}

const char* menuName(const Model& m) {
  switch (m.screen) {
    case Screen::Pair: return "PAIR";
    case Screen::Settings: return m.settingsPage == 0 ? "SETTINGS 1/3" : m.settingsPage == 1 ? "SETTINGS 2/3" : "SETTINGS 3/3";
    case Screen::Alerts: return "ALERTS";
    case Screen::View: break;
  }
  return "";
}

// Right side of the header: busy text, the setup screen's title, the menu name, NET on the overview, or the
// battery state.
void drawRight(lgfx::LovyanGFX& g, const Model& m, int minX, int top, const ChromeStyle& st) {
  const int avail = kRight - minX;
  if (!m.status.busy.empty()) {
    std::string t = upper(m.status.busy);
    std::string shown = t + "...";
    int extra = fitSpacing(g, shown, avail);
    while (extra < 0 && !t.empty()) {
      t.erase(utf8Prev(t, t.size()));  // a whole UTF-8 character, never part of one
      while (!t.empty() && t.back() == ' ') t.pop_back();
      shown = t + "...";
      extra = fitSpacing(g, shown, avail);
    }
    if (extra >= 0) rightText(g, shown, extra, top, st.accent);
    return;
  }
  if (m.status.setup.mode != websetup::Mode::Off) {
    const std::string t = upper(setup::title(m.status.setup.mode));
    const int extra = fitSpacing(g, t, avail);
    if (extra >= 0) rightText(g, t, extra, top, st.accent);
    return;
  }
  if (m.screen != Screen::View) {
    const std::string t = menuName(m);
    const int extra = fitSpacing(g, t, avail);
    if (extra >= 0) rightText(g, t, extra, top, st.label);
    return;
  }
  const int idx = view::shownBattery(m.view, static_cast<int>(m.batteries.size()));
  if (idx < 0) {
    std::vector<float> fresh;
    for (const BatteryView& b : m.batteries)
      if (b.hasReading && !b.stale) fresh.push_back(b.reading.power_w);
    const uint16_t col = fresh.empty() ? st.label : st.text;
    std::string t = view::netText(fresh);
    int extra = fitSpacing(g, t, avail);
    if (extra < 0) {  // drop "NET " before giving up
      t = t.substr(4);
      extra = fitSpacing(g, t, avail);
    }
    if (extra >= 0) rightText(g, t, extra, top, col);
    return;
  }
  const BatteryView& b = m.batteries[idx];
  const view::Look l = lookOf(b);
  const std::string t = view::lookLabel(l, b.alerts);
  const uint16_t col = levelColor(st, view::socLevel(l, b.reading.soc_pct));
  constexpr int kGlyph = 7 + 6;  // glyph and its gap
  int extra = fitSpacing(g, t, avail - kGlyph);
  if (extra >= 0) {
    const int w = spacedWidth(g, t.c_str(), extra);
    glyph(g, l, kRight - w - kGlyph, kMid, col);
    rightText(g, t, extra, top, col);
    return;
  }
  extra = fitSpacing(g, t, avail);
  if (extra >= 0) rightText(g, t, extra, top, col);
}

// One bar label centred at cx; arrow -1 draws a left triangle before it, +1 a right one after it.
void barLabel(lgfx::LovyanGFX& g, const char* text, int cx, uint16_t col, int arrow, int extra) {
  constexpr int kArrowW = 4, kArrowGap = 7;
  const int tw = spacedWidth(g, text, extra);
  int x = cx - (tw + (arrow != 0 ? kArrowW + kArrowGap : 0)) / 2;
  if (arrow < 0) {
    g.fillTriangle(x, kBarMid, x + kArrowW - 1, kBarMid - 3, x + kArrowW - 1, kBarMid + 3, col);
    x += kArrowW + kArrowGap;
  }
  g.setTextColor(col);
  spaced(g, text, x, textTop(g, kBarMid), extra);
  if (arrow > 0) {
    const int ax = x + tw + kArrowGap;
    g.fillTriangle(ax + kArrowW - 1, kBarMid, ax, kBarMid - 3, ax, kBarMid + 3, col);
  }
}

}  // namespace

int spaced(lgfx::LovyanGFX& g, const char* text, int x, int y, int extra) {
  g.setTextDatum(top_left);
  char one[5] = {0};
  int cx = x;
  for (const char* p = text; *p;) {
    const size_t n = utf8Len(p);
    std::memcpy(one, p, n);
    one[n] = 0;
    g.drawString(one, cx, y);
    cx += g.textWidth(one) + extra;
    p += n;
  }
  return cx > x ? cx - x - extra : 0;
}

int spacedWidth(lgfx::LovyanGFX& g, const char* text, int extra) {
  char one[5] = {0};
  int w = 0;
  for (const char* p = text; *p;) {
    const size_t n = utf8Len(p);
    std::memcpy(one, p, n);
    one[n] = 0;
    w += g.textWidth(one) + extra;
    p += n;
  }
  return w > 0 ? w - extra : 0;
}

void glyph(lgfx::LovyanGFX& g, view::Look l, int x, int yMid, uint16_t col) {
  switch (l) {
    case view::Look::Charging: g.fillTriangle(x, yMid + 3, x + 6, yMid + 3, x + 3, yMid - 3, col); break;
    case view::Look::Discharging: g.fillTriangle(x, yMid - 3, x + 6, yMid - 3, x + 3, yMid + 3, col); break;
    case view::Look::Alert:
      g.fillRect(x + 2, yMid - 4, 2, 6, col);
      g.fillRect(x + 2, yMid + 3, 2, 2, col);
      break;
    case view::Look::Idle:
    case view::Look::Waiting:
    case view::Look::Stale: g.fillRect(x, yMid - 3, 6, 6, col); break;
  }
}

void dashedRect(lgfx::LovyanGFX& g, int x, int y, int w, int h, uint16_t col) {
  constexpr int kDash = 4, kPitch = 7;  // 4 px dash, 3 px gap
  for (int i = 0; i < w; i += kPitch) {
    const int len = std::min(kDash, w - i);
    g.drawFastHLine(x + i, y, len, col);
    g.drawFastHLine(x + i, y + h - 1, len, col);
  }
  for (int i = 0; i < h; i += kPitch) {
    const int len = std::min(kDash, h - i);
    g.drawFastVLine(x, y + i, len, col);
    g.drawFastVLine(x + w - 1, y + i, len, col);
  }
}

void segBar(lgfx::LovyanGFX& g, int x, int y, int w, int h, int segments, int lit, uint16_t col, uint16_t track,
            int gap) {
  if (segments <= 0) return;
  const int cell = (w - gap * (segments - 1)) / segments;
  for (int i = 0; i < segments; i++) g.fillRect(x + i * (cell + gap), y, cell, h, i < lit ? col : track);
}

std::string upper(std::string s) {
  for (char& ch : s) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
  return s;
}

void drawHeader(lgfx::LovyanGFX& g, const Model& m, const ChromeStyle& st) {
  const StatusView& s = m.status;
  g.setFont(st.font);
  g.setTextSize(1);
  const int top = textTop(g, kMid);
  int x = 4;
  g.setTextColor(s.clockValid ? st.text : st.amber);
  const int clockW = spaced(g, s.clock.c_str(), x, top, 1);
  g.drawFastHLine(0, st.ruleY, g.width(), st.rule);
  g.drawFastHLine(x, st.ruleY, clockW, st.ruleAccent);
  x += clockW + 8;
  wifiIcon(g, x, s.wifi ? levelColor(st, view::wifiSignal(s.wifiRssi)) : st.grey);
  x += 12 + 6;
  if (s.mqttEnabled) {
    g.setTextColor(s.mqttConnected ? st.green : st.red);
    x += spaced(g, "M", x, top, 0) + 6;
  }
  x = deviceBattery(g, x, top, s, st) + 6;
  if (!s.sdOk) {
    g.setTextColor(st.red);
    x += spaced(g, "NO SD", x, top, 1) + 6;
  }
  drawRight(g, m, x + 2, top, st);
}

void drawButtonBar(lgfx::LovyanGFX& g, const Model& m, const ChromeStyle& st) {
  g.drawFastHLine(0, st.barLineY, g.width(), st.barLine);
  g.setFont(st.barFont);
  g.setTextSize(1);
  if (m.status.setup.mode != websetup::Mode::Off) {
    barLabel(g, "CLOSE", 160, st.accent, 0, st.barExtra);
    return;
  }
  if (m.screen == Screen::View) {
    barLabel(g, "PREV", 53, st.barText, -1, st.barExtra);
    barLabel(g, "MODE", 160, st.accent, 0, st.barExtra);
    barLabel(g, "NEXT", 267, st.barText, 1, st.barExtra);
    return;
  }
  barLabel(g, "BACK", 53, st.barText, -1, st.barExtra);
  barLabel(g, "CLOSE", 160, st.accent, 0, st.barExtra);
  if (m.screen == Screen::Settings) barLabel(g, "NEXT", 267, st.barText, 1, st.barExtra);
}

}  // namespace bms::ui::chrome
