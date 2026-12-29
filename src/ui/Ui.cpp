#include "ui/Ui.h"
#include <M5Unified.h>
#include <Arduino.h>
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include "core/TextFormat.h"
#include "core/ViewMath.h"
#include "ui/Hud.h"
#include "ui/Neon.h"
#include "ui/Retro.h"
#include "ui/Splash.h"

namespace bms::ui {

std::string fmt(const char* format, ...) {
  char buf[96];
  va_list ap;
  va_start(ap, format);
  vsnprintf(buf, sizeof buf, format, ap);
  va_end(ap);
  return buf;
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
  bool ok = canvas_->createSprite(M5.Display.width(), M5.Display.height()) != nullptr;
  if (!ok) {
    canvas_->setPsram(false);
    ok = canvas_->createSprite(M5.Display.width(), M5.Display.height()) != nullptr;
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
    case ThemeId::Neon: return neon::renderer();
    case ThemeId::Meter: return retro::meterRenderer();
    case ThemeId::Nixie: return retro::nixieRenderer();
    case ThemeId::Matrix: return retro::matrixRenderer();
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
  t.drawButtonBar(c, m);
  if (canvas_) canvas_->pushSprite(0, 0);
}

bool Ui::renderPulse(const Model& m) {
  if (!hasPulseCells()) return false;
  pulseRenderer_->drawPulse(*canvas_, pulses_, m);
  // Push the cells only: pushSprite sends just what lies inside the display's clip rect (LGFXBase::pushImage).
  for (const PulseCell& p : pulses_) {
    M5.Display.setClipRect(p.x, p.y, p.w, p.h);
    canvas_->pushSprite(0, 0);
  }
  M5.Display.clearClipRect();
  return true;
}

void Ui::showSplash(const std::string& status) {
  pulses_.clear();  // the startup screen overwrites the sprite
  if (!splashLogoDrawn_) {  // once per boot: the PNG decode is the slow part; later steps repaint the status strip only
    splash::drawLogo(*gfx_);
    splashLogoDrawn_ = true;
  }
  splash::drawStatus(*gfx_, status);
  if (canvas_) canvas_->pushSprite(0, 0);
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
  c.fillRect(x, y, w, h, color);
  c.drawRect(x, y, w, h, pal_->buttonEdge);
  if (color != pal_->button) textColor = pal_->bg;  // a lit button (e.g. On) is bright: dark text reads better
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
  const int labelEnd = 8 + c.textWidth(label);
  c.setFont(pal_->labelBold);
  c.setTextDatum(middle_center);
  std::string v = value;  // without its spaces where wide letters would run into the label or the buttons
  const int half = c.textWidth(v.c_str()) / 2;
  if (labelEnd + 6 > 160 - half || 160 + half > 202) v.erase(std::remove(v.begin(), v.end(), ' '), v.end());
  c.drawString(v.c_str(), 160, y + 15);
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

}  // namespace bms::ui
