// Frame, header, tab bar and the shared widgets of the Tab5's screens. The screens are in WideScreens.cpp.
#include "ui/wide/WideUi.h"
#include <M5Unified.h>
#include <algorithm>
#include <cstring>
#include "core/Color565.h"
#include "core/TextFormat.h"
#include "core/WebSetup.h"
#include "ui/Chrome.h"
#include "ui/Ui.h"
#include "ui/retro/Dots.h"
#include "ui/retro/MeterFace.h"
#include "ui/wide/Style.h"
#include "ui/wide/splash_logo_wide.h"

namespace bms::ui::wide {

void WideUi::begin() {
  canvas_ = new M5Canvas(&M5.Display);
  canvas_->setColorDepth(16);
  canvas_->setPsram(true);
  if (canvas_->createSprite(kW, kH)) {
    gfx_ = canvas_;
    shown_.resize(static_cast<size_t>(kW) * kH);
  } else {
    Serial.println("ui: sprite alloc FAILED");
    delete canvas_;
    canvas_ = nullptr;
    gfx_ = &M5.Display;
  }
  skin_ = &skinOf(ThemeId::Neon);
}

// Sends the changed tiles in the area. Comparing the whole screen takes about 65 ms, so small updates name theirs.
void WideUi::push(int ax, int ay, int aw, int ah) {
  if (!canvas_) return;
  constexpr int kTileW = 80, kTileH = 40;
  constexpr int kDarken = 170;  // of 255: a third of each colour is left
  if (dimmed_) dimBuf_.resize(static_cast<size_t>(kW) * kTileH);
  const auto* now = static_cast<const uint16_t*>(canvas_->getBuffer());
  auto& d = M5.Display;
  if (!shownValid_) ax = ay = 0, aw = kW, ah = kH;
  const int x0 = std::max(0, ax) / kTileW * kTileW, x1 = std::min(kW, (ax + aw + kTileW - 1) / kTileW * kTileW);
  const int y0 = std::max(0, ay) / kTileH * kTileH, y1 = std::min(kH, ay + ah);
  d.startWrite();
  for (int y = y0; y < y1; y += kTileH) {
    int from = -1;  // first column of a run of changed tiles
    for (int x = x0; x <= x1; x += kTileW) {
      bool changed = false;
      for (int r = 0; x < x1 && r < kTileH && !changed; r++) {
        const size_t at = static_cast<size_t>(y + r) * kW + x;
        changed = !shownValid_ || std::memcmp(now + at, &shown_[at], kTileW * 2) != 0;
      }
      if (changed && from < 0) from = x;
      if (changed || from < 0) continue;
      d.setClipRect(from, y, x - from, kTileH);
      if (dimmed_) {
        const int w = x - from;
        for (int r = 0; r < kTileH; r++)
          for (int c = 0; c < w; c++)
            dimBuf_[r * w + c] = __builtin_bswap16(blend565(__builtin_bswap16(now[static_cast<size_t>(y + r) * kW + from + c]), 0, kDarken));
        d.pushImage(from, y, w, kTileH, reinterpret_cast<const lgfx::swap565_t*>(dimBuf_.data()));
      } else {
        canvas_->pushSprite(0, 0);
      }
      for (int r = 0; r < kTileH; r++) {
        const size_t at = static_cast<size_t>(y + r) * kW + from;
        std::memcpy(&shown_[at], now + at, (x - from) * 2);
      }
      from = -1;
    }
  }
  d.clearClipRect();
  d.endWrite();
  shownValid_ = true;
}

void WideUi::setDimmed(bool dimmed) {
  if (dimmed == dimmed_) return;
  dimmed_ = dimmed;
  if (!shownValid_) return;  // nothing on the panel yet
  shownValid_ = false;
  push();
}

void WideUi::render(const Model& m) {
  splashLogoDrawn_ = false;
  hits_.clear();
  pulses_.clear();
  downMarks_.clear();
  timeText_ = timeText(m);
  skin_ = &skinOf(m.theme);
  gfx_->fillScreen(skin_->bg);
  drawHeader(m);
  if (m.status.setup.mode != websetup::Mode::Off) {
    drawSetup(m);
  } else {
    const int n = static_cast<int>(m.batteries.size());
    const int idx = view::shownBattery(m.view, n);
    switch (m.screen) {
      case Screen::View:
        if (n == 0) drawEmpty();
        else if (idx >= 0) drawDetail(m, idx);
        else if (n == 2) drawPairOfCards(m);
        else drawGrid(m);
        break;
      case Screen::Pair: drawPair(m); break;
      case Screen::Settings:
      case Screen::Alerts: drawSettings(m); break;  // one page holds both
    }
  }
  drawBar(m);
  push();
}

std::string WideUi::timeText(const Model& m) {
  if (m.status.setup.mode != websetup::Mode::Off) return websetup::countdown(m.status.setup.msLeft);
  std::string s = m.ip + "|";
  for (const BatteryView& b : m.batteries)
    if (linkDown(b)) s += ageText(b.ageS) + "|";
  return s;
}

bool WideUi::renderTick(const Model& m) {
  if (!canvas_ || splashLogoDrawn_ || timeText(m) != timeText_) return false;
  gfx_->fillRect(0, 0, kW, kHeaderH, skin_->bg);
  drawHeader(m);
  push(0, 0, kW, kHeaderH);
  for (const Mark& k : downMarks_) {
    gfx_->fillRect(k.x, k.y, k.w, k.h, skin_->card);
    if (m.blinkOn) fillMark(*gfx_, false, k.x + k.w / 2, k.y, k.w, k.h, k.col);
    push(k.x, k.y, k.w, k.h);
  }
  renderPulse(m);
  return true;
}

bool WideUi::renderPulse(const Model& m) {
  if (!hasPulseCells()) return false;
  for (const PulseCell& c : pulses_) {
    pulseCell(c, m.pulse);
    push(c.x, c.y, c.w, c.h);
  }
  return true;
}

void WideUi::showSplash(const std::string& status) {
  pulses_.clear();
  hits_.clear();
  skin_ = &skinOf(ThemeId::Neon);
  if (!splashLogoDrawn_) {
    gfx_->fillScreen(TFT_BLACK);
    gfx_->drawPng(kSplashLogo, sizeof kSplashLogo, (kW - kSplashLogoW) / 2, 40);
    text(title(), "W4MHI", kW - 32, 28, 0x0479, 2);  // #058CC9
    splashLogoDrawn_ = true;
  }
  gfx_->fillRect(0, 610, kW, kH - 610, TFT_BLACK);
  text(small(), status.empty() ? "v" FW_VERSION : status + " \xC2\xB7 v" FW_VERSION, kW / 2, 640, 0x8C72, 1);
  push();
}

Hit WideUi::hitAt(int x, int y) const {
  for (auto it = hits_.rbegin(); it != hits_.rend(); ++it)
    if (x >= it->x && x < it->x + it->w && y >= it->y && y < it->y + it->h) return *it;
  return {0, 0, 0, 0, Action::None, 0};
}

bool WideUi::showPress(const Hit& h) {
  if (!canvas_ || !shownValid_) return false;
  const int x0 = std::max(0, h.x), y0 = std::max(0, h.y), x1 = std::min(kW, h.x + h.w), y1 = std::min(kH, h.y + h.h);
  if (x1 <= x0 || y1 <= y0) return false;
  // A button is tinted; a large area (a battery's card) gets a frame only.
  const bool large = h.h > 100;
  constexpr int kFrame = 4;
  auto* px = static_cast<uint16_t*>(canvas_->getBuffer());
  for (int y = y0; y < y1; y++) {
    uint16_t* row = px + static_cast<size_t>(y) * kW;
    const bool edgeRow = y < y0 + kFrame || y >= y1 - kFrame;
    for (int x = x0; x < x1; x++) {
      if (large && !edgeRow && x == x0 + kFrame) x = std::max(x, x1 - kFrame);
      row[x] = __builtin_bswap16(blend565(__builtin_bswap16(row[x]), skin_->accent, large ? 200 : 90));
    }
  }
  push(x0, y0, x1 - x0, y1 - y0);
  return true;
}

// --- Widgets -----------------------------------------------------------------------------------------------------

int WideUi::textW(const Font& f, const std::string& s) {
  if (f.dots) return retro::dotTextW(f.dots, s);
  gfx_->setFont(f.font);
  gfx_->setTextSize(1);
  return gfx_->textWidth(s.c_str());
}

int WideUi::text(const Font& f, const std::string& s, int x, int capTop, uint16_t col, int align) {
  const int w = textW(f, s);
  if (f.dots) {
    retro::dotText(*gfx_, f.dots, s, x - (align == 1 ? w / 2 : align == 2 ? w : 0), capTop, col);
    return w;
  }
  gfx_->setTextColor(col);  // no background colour: glyph edges blend with what is drawn already
  gfx_->setTextDatum(top_left);
  gfx_->drawString(s.c_str(), x - (align == 1 ? w / 2 : align == 2 ? w : 0), capTop - (f.base - f.cap));
  return w;
}

std::string WideUi::fit(const Font& f, const std::string& s, int maxW) {
  return bms::fitText(s, maxW, [&](const std::string& t) { return textW(f, t); });
}

void WideUi::button(int x, int y, int w, int h, const std::string& label, Action a, int arg) {
  button(x, y, w, h, label, a, arg, skin_->edge, skin_->text);
}

void WideUi::button(int x, int y, int w, int h, const std::string& label, Action a, int arg, uint16_t edge,
                    uint16_t col) {
  gfx_->fillRoundRect(x, y, w, h, skin_->hud ? 0 : 10, edge);
  gfx_->fillRoundRect(x + 2, y + 2, w - 4, h - 4, skin_->hud ? 0 : 8, skin_->button);
  text(small(), label, x + w / 2, y + (h - small().cap) / 2, col, 1);
  addHit(x - 4, y - 4, w + 8, h + 8, a, arg);
}

void WideUi::card(int x, int y, int w, int h) {
  if (skin_->hud) {
    hudPanel(x, y, w, h, skin_->accent);
    return;
  }
  gfx_->fillRoundRect(x, y, w, h, 16, skin_->card);
  gfx_->drawRoundRect(x, y, w, h, 16, skin_->edge);
  gfx_->drawRoundRect(x + 1, y + 1, w - 2, h - 2, 15, skin_->edge);
}

int WideUi::pill(const BatteryView& b, const std::string& s, int right, int y) {
  constexpr int kPillH = 40, kPad = 18;
  const uint16_t col = skin_->battery(b);
  const int w = textW(small(), s) + 2 * kPad, x = right - w;
  gfx_->fillRoundRect(x, y, w, kPillH, kPillH / 2, col);
  gfx_->fillRoundRect(x + 2, y + 2, w - 4, kPillH - 4, kPillH / 2 - 2, skin_->card);
  text(small(), s, x + kPad, y + (kPillH - small().cap) / 2, col);
  return w;
}

void WideUi::pulseCell(const PulseCell& c, int level) {
  gfx_->fillRoundRect(c.x, c.y, c.w, c.h, 5, blend565(skin_->track, c.col, level >= 0 ? level : 96));
}

void WideUi::battery(const BatteryView& b, const Model& m, int x, int y, int w, int h, bool vertical) {
  constexpr int kSegs = view::kBatterySegments, kInset = 10, kGap = 7, kNub = 14;
  const uint16_t col = skin_->battery(b);
  if (vertical) gfx_->fillRoundRect(x + w / 3, y - kNub + 4, w / 3, kNub, 5, col);
  else gfx_->fillRoundRect(x + w - 4, y + h / 3, kNub, h / 3, 5, col);
  gfx_->fillRoundRect(x, y, w, h, 14, col);
  gfx_->fillRoundRect(x + 4, y + 4, w - 8, h - 8, 10, skin_->card);
  const int lit = b.hasReading ? view::litSegments(b.reading.soc_pct, kSegs) : 0;
  const int pulse = view::pulseSegment(b.hasReading, b.stale, b.reading.current_a, b.reading.soc_pct, kSegs);
  const int len = (vertical ? h : w) - 2 * kInset, thick = (vertical ? w : h) - 2 * kInset;
  for (int i = 0; i < kSegs; i++) {
    const int from = i * (len + kGap) / kSegs, to = (i + 1) * (len + kGap) / kSegs - kGap;
    PulseCell c{x + kInset + (vertical ? 0 : from), vertical ? y + h - kInset - to : y + kInset,
                vertical ? thick : to - from, vertical ? to - from : thick, col};
    if (i == pulse) {
      pulseCell(c, m.pulse);
      pulses_.push_back(c);
    } else {
      gfx_->fillRoundRect(c.x, c.y, c.w, c.h, 5, i < lit ? col : skin_->track);
    }
  }
}

// The charge with its % and direction mark; returns the right edge.
int WideUi::soc(const BatteryView& b, bool blinkOn, int x, int capTop, bool large) {
  const Font& f = large ? huge() : big();
  const uint16_t col = skin_->battery(b);
  x += text(f, b.hasReading ? std::to_string(b.reading.soc_pct) : "--", x, capTop, linkDown(b) ? skin_->grey : skin_->text);
  if (!b.hasReading) return x;
  const Font& p = large ? big() : small();
  x += 8 + text(p, "%", x + 8, capTop + f.cap - p.cap, col);
  const view::Mark mark = markOf(b);
  if (mark == view::Mark::None) return x;
  const int w = large ? 52 : 26, h = large ? 44 : 22;
  directionMark(b, blinkOn, x + 16, capTop + (large ? 8 : (f.cap - h) / 2), w, h);
  return x + 16 + w;
}

void WideUi::directionMark(const BatteryView& b, bool blinkOn, int x, int y, int w, int h) {
  const view::Mark mark = markOf(b);
  const uint16_t col = skin_->battery(b);
  if (view::markShown(mark, blinkOn)) fillMark(*gfx_, mark == view::Mark::Up, x + w / 2, y, w, h, col);
  if (mark == view::Mark::Down) downMarks_.push_back({x, y, w, h, col});
}

// 0 volts, 1 amps, 2 watts, 3 temperature: a label over the number and its unit; 52 rows.
void WideUi::value(const BatteryView& b, const Model& m, int which, int x, int y) {
  static const char* const kLabels[] = {"VOLTAGE", "CURRENT", "POWER", "TEMP"};
  const bool hot = !linkDown(b) && b.alerts.isActive(AlertKind::TempHigh);
  const view::Readout r = view::readout(b.reading, b.hasReading, m.unit, hot);
  const std::string num[] = {r.volts, r.amps, r.watts, r.temp};
  const std::string unit[] = {"V", "A", "W", std::string("\xC2\xB0") + view::unitLetter(m.unit)};
  text(tag(), kLabels[which], x, y, skin_->label);
  const uint16_t col = linkDown(b) ? skin_->grey : which == 3 && hot ? skin_->red : skin_->text;
  const int w = text(medium(), num[which], x, y + 24, col);
  if (b.hasReading) text(small(), unit[which], x + w + (which == 3 ? 0 : 6), y + 24 + medium().cap - small().cap, skin_->label);
}

// Every cell with its voltage and a bar over the cell-low..cell-high limits, in `cols` columns.
void WideUi::cells(const BatteryView& b, const Model& m, int x, int y, int w, int h, int cols) {
  const BatteryReading& r = b.reading;
  const int n = b.hasReading ? std::min<int>(r.cell_count, kMaxCells) : 0;
  if (n == 0) {
    text(small(), b.hasReading ? "NO CELL DATA" : "NO READING YET", x, y + 8, skin_->grey);
    return;
  }
  const AlertLimits lim = m.settings ? m.settings->alerts : AlertLimits{};
  const int lo = lround(lim.cell_low_v * 1000), hi = lround(lim.cell_high_v * 1000);
  const int rows = (n + cols - 1) / cols, pitch = std::min(58, h / rows), colW = (w + 32) / cols;
  // The dots are wide: two-digit cell numbers push the values to the right.
  const int valueX = skin_->matrix ? (n > 9 ? 66 : 48) : 48, barX = skin_->matrix ? valueX + 104 : 126;
  const uint16_t normal = skin_->matrix ? matrixColour(b) : skin_->text;
  for (int i = 0; i < n; i++) {
    const int cx = x + i / rows * colW, cy = y + i % rows * pitch, mv = r.cells_mv[i];
    const bool out = mv < lo || mv > hi;
    text(small(), fmt("C%d", i + 1), cx, cy, skin_->label);
    text(small(), fmt("%.3f", mv / 1000.0f), cx + valueX, cy, linkDown(b) ? skin_->grey : out ? skin_->red : normal);
    const int bx = cx + barX, bw = colW - 32 - barX;
    if (bw < 20) continue;
    const float part = hi > lo ? std::max(0.0f, std::min(1.0f, static_cast<float>(mv - lo) / (hi - lo))) : 0;
    if (skin_->matrix) {
      retro::ledBar(*gfx_, bx, cy + 2, bw, 16, std::max(4, bw / 12), linkDown(b) ? 0 : part, out ? skin_->red : normal, skin_->track);
      continue;
    }
    if (skin_->nixie) {
      neonBar(bx, cy + small().cap / 2 - 8, bw, 16, part, linkDown(b) ? 0 : out ? 2 : 1);
      continue;
    }
    if (skin_->meter) {
      retro::glassBulbs(*gfx_, bx, cy + small().cap / 2, bw, part, linkDown(b) ? 0 : out ? 2 : 1, skin_->card, 28);
      continue;
    }
    if (skin_->hud) {
      const int segs = bw / 13;
      chrome::segBar(*gfx_, bx, cy + 2, bw, 14, segs, std::max(1, static_cast<int>(lround(part * segs))),
                     linkDown(b) ? skin_->grey : out ? skin_->red : skin_->green, skin_->track, 3);
      continue;
    }
    gfx_->fillRoundRect(bx, cy + 2, bw, 14, 7, skin_->track);
    const int lit = std::max(14, static_cast<int>(part * bw));
    gfx_->fillRoundRect(bx, cy + 2, lit, 14, 7, linkDown(b) ? skin_->grey : out ? skin_->red : skin_->green);
  }
}

// MIN, MAX and SPREAD of the cells, spread over w.
void WideUi::stats(const BatteryView& b, int x, int y, int w) {
  const bool k = b.hasReading && b.reading.cell_count > 0;
  std::string v[] = {k ? fmt("%.3f V", b.reading.cellMinMv() / 1000.0f) : "--",
                           k ? fmt("%.3f V", b.reading.cellMaxMv() / 1000.0f) : "--",
                           k ? fmt("%u mV", b.reading.cellSpreadMv()) : "--"};
  const char* const kLabels[] = {"MIN", "MAX", skin_->matrix ? "DIFF" : "SPREAD"};
  const uint16_t normal = skin_->matrix ? matrixColour(b) : skin_->text;
  if (skin_->nixie || skin_->matrix) {  // a wide font: the space goes evenly between the three
    int sum = 0;
    for (int i = 0; i < 3; i++) sum += textW(tag(), kLabels[i]) + 10 + textW(small(), v[i]);
    if (k && w - sum < 40) {  // too tight: the volts go without their unit
      sum -= textW(small(), v[0]) + textW(small(), v[1]);
      for (int i = 0; i < 2; i++) v[i].resize(v[i].size() - 2), sum += textW(small(), v[i]);
    }
    for (int i = 0; i < 3; i++) {
      x += text(tag(), kLabels[i], x, y + small().cap - tag().cap, skin_->label) + 10;
      const bool over = i == 2 && !linkDown(b) && b.alerts.isActive(AlertKind::CellSpread);
      x += text(small(), v[i], x, y, linkDown(b) ? skin_->grey : over ? skin_->red : normal) + (w - sum) / 2;
    }
    return;
  }
  const bool wide = !linkDown(b) && b.alerts.isActive(AlertKind::CellSpread);
  for (int i = 0; i < 3; i++) {
    const int cx = x + i * w / 3;
    const int lw = text(tag(), kLabels[i], cx, y + 4, skin_->label);
    text(small(), v[i], cx + lw + 10, y, linkDown(b) ? skin_->grey : i == 2 && wide ? skin_->red : skin_->text);
  }
}

// --- Header and tab bar ------------------------------------------------------------------------------------------

void WideUi::drawHeader(const Model& m) {
  const StatusView& s = m.status;
  const Skin& k = *skin_;
  const int cap = 21, mid = 32;
  gfx_->fillRect(0, kHeaderH - 2, kW, 2, k.rule);
  int x = 24 + text(title(), s.clock, 24, cap, s.clockValid ? k.text : k.amber) + 32;
  // WiFi as four signal bars.
  const view::Signal sig = s.wifi ? view::wifiSignal(s.wifiRssi) : view::Signal::None;
  const int bars = sig == view::Signal::Good ? 4 : sig == view::Signal::Fair ? 3 : sig == view::Signal::Poor ? 1 : 0;
  for (int i = 0; i < 4; i++)
    gfx_->fillRect(x + i * 9, mid + 11 - (6 + i * 5), 6, 6 + i * 5, i < bars ? k.level(sig) : k.track);
  x += 48;
  x += text(small(), s.wifi ? "WIFI" : "NO WIFI", x, 23, s.wifi ? k.label : k.grey) + 28;
  if (s.mqttEnabled) x += text(small(), "MQTT", x, 23, s.mqttConnected ? k.green : k.red) + 28;
  if (!s.sdOk) x += text(small(), "NO SD CARD", x, 23, k.red) + 28;
  if (s.deviceBatteryPct >= 0)  // unknown: nothing to show
    x += text(small(), fmt("%s %d%%", s.onUsb ? "USB" : "BATTERY", s.deviceBatteryPct), x, 23,
              k.level(view::deviceBatteryLevel(s.deviceBatteryPct))) + 28;

  std::vector<float> powers;
  for (const BatteryView& b : m.batteries)
    if (!linkDown(b)) powers.push_back(b.reading.power_w);
  int right = kW - 24;
  // Meter's overviews have it in the strip at the bottom.
  const bool strip = k.meter && m.screen == Screen::View && s.setup.mode == websetup::Mode::Off &&
                     view::shownBattery(m.view, m.batteries.size()) < 0;
  if (!m.batteries.empty() && !strip) {
    const std::string net = view::netText(powers);
    right -= (k.nixie ? glowText(title(), net, right, cap, k.bg, false, 2) : text(title(), net, right, cap, k.matrix && net.find('-') != std::string::npos ? k.amber : k.text, 2)) + 40;
  }
  if (s.setup.mode != websetup::Mode::Off) return;
  if (!s.busy.empty()) text(small(), chrome::upper(s.busy), right, 23, k.accent, 2);
  else if (!m.demo && !m.batteries.empty())
    text(small(), fmt(k.matrix ? "NEXT %d:%02d" : "NEXT READING %d:%02d", s.nextPollS / 60, s.nextPollS % 60), right, 23, k.label, 2);
}

void WideUi::drawBar(const Model& m) {
  struct Tab {
    std::string label;
    Action action;
    int arg;
    bool on;
  };
  std::vector<Tab> tabs;
  const int n = static_cast<int>(m.batteries.size());
  if (m.status.setup.mode != websetup::Mode::Off) {
    tabs.push_back({"CLOSE", Action::CloseSetup, 0, false});
  } else {
    const bool onView = m.screen == Screen::View;
    const int idx = view::shownBattery(m.view, n);
    if (n != 1) tabs.push_back({"OVERVIEW", Action::GoOverview, 0, onView && idx < 0});
    for (int i = 0; i < n; i++) tabs.push_back({m.batteries[i].entry.name, Action::OpenDetail, i, onView && idx == i});
    if (n > 0) tabs.push_back({"REFRESH", Action::PollNow, 0, false});
    tabs.push_back({"SETTINGS", Action::GoSettings, 0, !onView});
  }
  gfx_->fillRect(0, kBarY, kW, kH - kBarY, skin_->card);
  gfx_->fillRect(0, kBarY, kW, 2, skin_->rule);
  const int count = static_cast<int>(tabs.size());
  bool tight = false;  // Nixie's wide letters: all labels smaller when one would touch the next
  for (const Tab& t : tabs) tight = tight || (skin_->nixie && textW(small(), t.label) > kW / count - 32);
  const Font& f = tight ? tag() : small();
  for (int i = 0; i < count; i++) {
    const int x = i * kW / count, w = (i + 1) * kW / count - x;
    if (tabs[i].on) gfx_->fillRect(x + 16, kBarY, w - 32, 5, skin_->matrix ? skin_->text : skin_->accent);
    if (i > 0) gfx_->fillRect(x, kBarY + 20, 2, kH - kBarY - 40, skin_->rule);
    text(f, fit(f, tabs[i].label, w - 24), x + w / 2, kBarY + (kH - kBarY - f.cap) / 2,
         skin_->matrix ? (tabs[i].on ? skin_->text : skin_->label) : tabs[i].on ? skin_->accent : skin_->text, 1);
    addHit(x, kBarY, w, kH - kBarY, tabs[i].action, tabs[i].arg);
  }
}

}  // namespace bms::ui::wide
