#include "ui/Ui.h"
#include <M5Unified.h>
#include <Arduino.h>
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include "core/TextFormat.h"
#include "core/ViewMath.h"
#include "hw/Board.h"
#include "ui/Hud.h"
#include "ui/Neon.h"
#include "ui/Splash.h"

namespace bms::ui {

const Palette& classicPalette() {
  // bg, panel, button, buttonEdge (unused: rounded buttons), text, muted, accent, ok, warn, alert, stale
  static const Palette p{theme::kBg,     theme::kPanel, theme::kButton, theme::kButton, theme::kText, theme::kMuted,
                         theme::kAccent, theme::kOk,    theme::kWarn,   theme::kAlert,  theme::kStale,
                         &fonts::FreeSans9pt7b, &fonts::FreeSansBold9pt7b, false};
  return p;
}

std::string fmt(const char* format, ...) {
  char buf[96];
  va_list ap;
  va_start(ap, format);
  vsnprintf(buf, sizeof buf, format, ap);
  va_end(ap);
  return buf;
}

uint16_t socColor(int soc, bool stale) {
  if (stale) return theme::kStale;
  if (soc < 20) return theme::kAlert;
  if (soc < 50) return theme::kWarn;
  return theme::kOk;
}

size_t fitFont(lgfx::LovyanGFX& g, const lgfx::IFont* const* fonts, size_t count, const char* text, int maxW) {
  size_t i = 0;
  for (; i < count; i++) {
    g.setFont(fonts[i]);
    if (g.textWidth(text) <= maxW) return i;
  }
  g.setFont(fonts[count - 1]);
  return count - 1;
}

int markTopOnDigits(const lgfx::GFXfont& f, int textTop, int h) {
  lgfx::FontMetrics fm;
  f.getDefaultMetric(&fm);  // a top datum puts the baseline fm.baseline rows down (the font's tallest ascent)
  const lgfx::GFXglyph& zero = f.glyph['0' - f.first];  // FreeFonts: plain ASCII range, digits as tall as caps
  return textTop + fm.baseline + zero.yOffset + (zero.height - h) / 2;
}

view::Look lookOf(const BatteryView& b) { return view::look(b.hasReading, b.stale, b.alerts, b.reading.current_a); }

view::Mark markOf(const BatteryView& b) { return view::directionMark(b.hasReading, b.stale, b.reading.current_a); }

bool linkDown(const BatteryView& b) { return b.stale || !b.hasReading; }

TempUnit unitOf(const Model& m) { return m.unit; }

void fillMark(lgfx::LovyanGFX& g, bool up, int cx, int top, int w, int h, uint16_t col) {
  const int tip = up ? top : top + h - 1, base = up ? top + h - 1 : top;
  const int left = cx - w / 2, right = left + w - 1, even = 1 - w % 2;
  g.fillTriangle(left, base, right - even, base, cx - even, tip, col);
  if (even) g.fillTriangle(left + 1, base, right, base, cx, tip, col);
}

void Ui::begin() {
  canvas_ = new M5Canvas(&M5.Display);
  canvas_->setColorDepth(16);
  canvas_->setPsram(true);
  bool ok = canvas_->createSprite(ScreenMap::kWidth, ScreenMap::kHeight) != nullptr;
  if (!ok) {
    canvas_->setPsram(false);
    ok = canvas_->createSprite(ScreenMap::kWidth, ScreenMap::kHeight) != nullptr;
  }
  if (ok) {
    gfx_ = canvas_;
  } else {
    Serial.println("ui: sprite alloc FAILED");
    delete canvas_;
    canvas_ = nullptr;
    gfx_ = &M5.Display;
  }
}

const ThemeRenderer& Ui::renderer(ThemeId id) const {
  switch (id) {
    case ThemeId::Classic: return classic_;
    case ThemeId::Neon: return neon::renderer();
    case ThemeId::Hud: break;
  }
  return hud::renderer();
}

void Ui::render(const Model& m) {
  splashLogoDrawn_ = false;  // this frame overwrites the startup screen
  hits_.clear();
  pulses_.clear();
  lgfx::LovyanGFX& c = *gfx_;
  const ThemeRenderer& t = renderer(m.theme);
  pulseRenderer_ = &t;
  pal_ = &t.palette();
  top_ = t.contentTop();
  bottom_ = t.contentBottom();
  c.fillScreen(pal_->bg);
  t.drawHeader(c, m);
  if (m.status.setup.mode != websetup::Mode::Off) {
    t.drawSetupScreen(c, hits_, m);  // in place of the screen: it adds no pulse cells, so pulses_ stays empty
  } else {
    switch (m.screen) {
      case Screen::View: t.drawView(c, hits_, pulses_, m); break;
      case Screen::Pair: drawPair(m); break;
      case Screen::Settings: drawSettings(m); break;
      case Screen::Alerts: drawAlerts(m); break;
    }
  }
  if (board::drawsButtons()) drawSideButtons(m);
  else t.drawButtonBar(c, m);
  push();
}

bool Ui::renderPulse(const Model& m) {
  if (!hasPulseCells()) return false;
  pulseRenderer_->drawPulse(*canvas_, pulses_, m);
  // Push the cells only: pushSprite sends just what lies inside the display's clip rect (LGFXBase::pushImage).
  for (const PulseCell& p : pulses_) {
    const ScreenMap map = board::screenMap();
    M5.Display.setClipRect(map.x + p.x * map.scale, map.y + p.y * map.scale, p.w * map.scale, p.h * map.scale);
    push();
  }
  M5.Display.clearClipRect();
  return true;
}

void Ui::showSplash(const std::string& status) {
  pulses_.clear();  // the startup screen overwrites the sprite
  if (!splashLogoDrawn_) {  // once per boot: the PNG decode is the slow part; later steps repaint the status strip only
    splash::drawLogo(*gfx_);
    splashLogoDrawn_ = true;
    if (board::drawsButtons()) {  // no buttons on the startup screen
      M5.Display.fillRect(0, 0, board::screenMap().x, M5.Display.height(), TFT_BLACK);
      sideLabels_ = nullptr;
    }
  }
  splash::drawStatus(*gfx_, status);
  push();
}

void Ui::push() {
  if (!canvas_) return;
  const ScreenMap map = board::screenMap();
  if (map.scale == 1) {
    canvas_->pushSprite(0, 0);
    return;
  }
  // Whole-pixel scaling in bands: faster than pushRotateZoom, which samples every panel pixel.
  constexpr int kBandRows = 8;
  const int w = ScreenMap::kWidth * map.scale;
  static std::vector<uint16_t> band;
  band.resize(static_cast<size_t>(w) * map.scale * kBandRows);
  const auto* src = static_cast<const uint16_t*>(canvas_->getBuffer());
  int32_t cx, cy, cw, ch;  // renderPulse pushes only its clip rect: skip the bands outside it
  M5.Display.getClipRect(&cx, &cy, &cw, &ch);
  M5.Display.startWrite();
  for (int y = 0; y < ScreenMap::kHeight; y += kBandRows) {
    const int top = map.y + y * map.scale;
    if (top >= cy + ch || top + kBandRows * map.scale <= cy) continue;
    uint16_t* out = band.data();
    for (int r = 0; r < kBandRows; r++) {
      const uint16_t* in = src + (y + r) * ScreenMap::kWidth;
      uint16_t* line = out;
      for (int x = 0; x < ScreenMap::kWidth; x++)
        for (int k = 0; k < map.scale; k++) *out++ = in[x];
      for (int k = 1; k < map.scale; k++, out += w) std::copy(line, line + w, out);
    }
    M5.Display.pushImage(map.x, top, w, kBandRows * map.scale,
                         reinterpret_cast<const lgfx::swap565_t*>(band.data()));  // sprites store swapped 565
  }
  M5.Display.endWrite();
}

void Ui::drawSideButtons(const Model& m) {
  // The same labels as chrome::drawButtonBar.
  static const char* const kSetup[3] = {"", "CLOSE", ""};
  static const char* const kView[3] = {"PREV", "MODE", "NEXT"};
  static const char* const kSettings[3] = {"BACK", "CLOSE", "NEXT"};
  static const char* const kMenu[3] = {"BACK", "CLOSE", ""};
  const char* const* labels = m.status.setup.mode != websetup::Mode::Off ? kSetup
                              : m.screen == Screen::View               ? kView
                              : m.screen == Screen::Settings           ? kSettings
                                                                       : kMenu;
  if (labels == sideLabels_ && m.theme == sideTheme_) return;  // they stay on the panel between frames
  sideLabels_ = labels;
  sideTheme_ = m.theme;
  constexpr int kGap = 20;
  auto& d = M5.Display;
  const int w = board::screenMap().x, h = d.height() / 3;
  d.startWrite();
  d.fillRect(0, 0, w, d.height(), pal_->bg);
  d.setFont(&fonts::FreeSansBold24pt7b);
  d.setTextSize(1);
  d.setTextDatum(middle_center);
  for (int i = 0; i < 3; i++) {
    if (!*labels[i]) continue;
    const int y = i * h + kGap, bw = w - 2 * kGap, bh = h - 2 * kGap;
    const uint16_t edge = pal_->squareButtons ? pal_->buttonEdge : pal_->button;
    if (pal_->squareButtons) {
      d.fillRect(kGap, y, bw, bh, pal_->button);
      for (int t = 0; t < 3; t++) d.drawRect(kGap + t, y + t, bw - 2 * t, bh - 2 * t, edge);
    } else {
      d.fillRoundRect(kGap, y, bw, bh, 18, pal_->button);
    }
    d.setTextColor(i == 1 ? pal_->accent : pal_->text);
    d.drawString(labels[i], w / 2, y + bh / 2);
  }
  d.endWrite();
}

Hit Ui::hitAt(int x, int y) const {
  for (auto it = hits_.rbegin(); it != hits_.rend(); ++it)
    if (x >= it->x && x < it->x + it->w && y >= it->y && y < it->y + it->h) return *it;
  return {0, 0, 0, 0, Action::None, 0};
}

void Ui::addHit(int x, int y, int w, int h, Action a, int arg) { hits_.push_back({x, y, w, h, a, arg}); }

void Ui::button(int x, int y, int w, int h, const char* label, Action a, int arg) {
  button(x, y, w, h, label, a, arg, pal_->button);
}

void Ui::button(int x, int y, int w, int h, const char* label, Action a, int arg, uint16_t color) {
  lgfx::LovyanGFX& c = *gfx_;
  uint16_t textColor = pal_->text;
  if (pal_->squareButtons) {
    c.fillRect(x, y, w, h, color);
    c.drawRect(x, y, w, h, pal_->buttonEdge);
    if (color != pal_->button) textColor = pal_->bg;  // a lit button (e.g. On) is bright: dark text reads better
  } else {
    c.fillRoundRect(x, y, w, h, 6, color);
  }
  c.setFont(pal_->labelBold);
  c.setTextColor(textColor);
  c.setTextDatum(middle_center);
  c.drawString(label, x + w / 2, y + h / 2);
  addHit(x, y - 2, w, h + 4, a, arg);  // 2 px pad: rows are >= 34 px apart so neighbours never overlap
}

void Ui::stepperRow(int y, const char* label, const std::string& value, Action down, Action up, int arg, int h) {
  lgfx::LovyanGFX& c = *gfx_;
  c.setFont(pal_->label);
  c.setTextColor(pal_->text);
  c.setTextDatum(middle_left);
  c.drawString(label, 8, y + 15);
  c.setFont(pal_->labelBold);
  c.setTextDatum(middle_center);
  c.drawString(value.c_str(), 160, y + 15);
  button(208, y, 50, h, "-", down, arg);
  button(264, y, 50, h, "+", up, arg);
}

void Ui::toggleRow(int y, const char* label, bool on, Action a) {
  lgfx::LovyanGFX& c = *gfx_;
  c.setFont(pal_->label);
  c.setTextColor(pal_->text);
  c.setTextDatum(middle_left);
  c.drawString(label, 8, y + 15);
  button(208, y, 106, 30, on ? "On" : "Off", a, 0, on ? pal_->ok : pal_->button);
}

void Ui::directionMark(const BatteryView& b, bool blinkOn, int cx, int top, int w, int h, uint16_t col) {
  const view::Mark mark = markOf(b);
  if (view::markShown(mark, blinkOn)) fillMark(*gfx_, mark == view::Mark::Up, cx, top, w, h, col);
}

void Ui::drawStatus(const StatusView& s) {
  lgfx::LovyanGFX& c = *gfx_;
  const int mid = kStatusH / 2;
  c.fillRect(0, 0, c.width(), kStatusH, theme::kPanel);
  c.setFont(&fonts::FreeSansBold9pt7b);
  c.setTextDatum(middle_left);
  c.setTextColor(s.clockValid ? theme::kText : theme::kWarn);
  c.drawString(s.clock.c_str(), 4, mid);
  c.setFont(&fonts::Font2);
  // Left flags are placed by their real width so none can run into the right-hand text.
  int x = 58;
  auto flag = [&](const char* text, uint16_t color) {
    c.setTextColor(color);
    c.drawString(text, x, mid);
    x += c.textWidth(text) + 8;
  };
  const bool setup = s.setup.mode != websetup::Mode::Off;
  flag(setup ? "SETUP" : "WiFi", setup ? theme::kAccent : (s.wifi ? theme::kOk : theme::kMuted));
  if (s.mqttEnabled) flag("MQTT", s.mqttConnected ? theme::kOk : theme::kAlert);
  if (!s.sdOk) flag("NO SD", theme::kAlert);
  const int avail = c.width() - 4 - (x - 2);  // room left for the right-hand text

  c.setTextDatum(middle_right);
  std::string right;
  if (!s.busy.empty()) {
    c.setTextColor(theme::kAccent);
    std::string t = s.busy;
    right = t + "...";
    // Drop whole UTF-8 characters (never part of one) before the "...", keeping at least one.
    while (utf8Prev(t, t.size()) > 0 && c.textWidth(right.c_str()) > avail) {
      t.erase(utf8Prev(t, t.size()));
      right = t + "...";
    }
  } else {
    // Longest form that fits: "USB 100%  next 4:21", then "USB 100% 4:21", then "USB 4:21"; "--" for the % when
    // the power chip read failed.
    const char* src = s.onUsb ? "USB" : "BAT";
    const std::string pct = view::deviceBatteryText(s.deviceBatteryPct);
    const int m = s.nextPollS / 60, sec = s.nextPollS % 60;
    const std::string forms[] = {fmt("%s %s  next %d:%02d", src, pct.c_str(), m, sec),
                                 fmt("%s %s %d:%02d", src, pct.c_str(), m, sec), fmt("%s %d:%02d", src, m, sec)};
    size_t pick = 2;
    for (size_t i = 0; i < 3; i++) {
      if (c.textWidth(forms[i].c_str()) <= avail) {
        pick = i;
        break;
      }
    }
    right = forms[pick];
    // The "USB 100%" (or "USB") head in the charge colour, the rest in the text colour; same right edge as before.
    const size_t headLen = pick == 0 ? right.find("  next") : right.rfind(' ');
    uint16_t headCol = theme::kText;
    switch (view::deviceBatteryLevel(s.deviceBatteryPct)) {
      case view::Signal::Good: headCol = theme::kOk; break;
      case view::Signal::Fair: headCol = theme::kWarn; break;
      case view::Signal::Poor: headCol = theme::kAlert; break;
      case view::Signal::None: break;  // unknown ("--"): the text colour
    }
    const std::string head = right.substr(0, headLen), tail = right.substr(headLen);
    c.setTextColor(theme::kText);
    c.drawString(tail.c_str(), c.width() - 4, mid);
    c.setTextColor(headCol);
    c.drawString(head.c_str(), c.width() - 4 - c.textWidth(tail.c_str()), mid);
    return;
  }
  c.drawString(right.c_str(), c.width() - 4, mid);
}

}  // namespace bms::ui
