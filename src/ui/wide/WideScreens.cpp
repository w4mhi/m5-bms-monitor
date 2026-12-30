// The Tab5's screens: overviews, one battery, settings (with the alert limits), pairing and network setup.
#include <M5Unified.h>
#include <algorithm>
#include "core/TextFormat.h"
#include "core/WebSetup.h"
#include "ui/Chrome.h"
#include "ui/SetupScreen.h"
#include "ui/Ui.h"
#include "ui/wide/Style.h"
#include "ui/wide/WideUi.h"

namespace bms::ui::wide {

namespace {

constexpr int kMargin = 16;

// "FULL IN" / "TIME LEFT" and the time, only while charging or discharging with a known estimate.
struct Remaining {
  const char* label = nullptr;
  std::string time;
};
Remaining remaining(const BatteryView& b) {
  if (linkDown(b)) return {};
  const view::Estimate e = view::estimate(b.reading);
  if (e.kind == view::Estimate::Kind::Full && e.minutes > 0) return {"FULL IN", view::durationText(e.minutes, false)};
  if (e.kind == view::Estimate::Kind::Left) return {"TIME LEFT", view::durationText(e.minutes, false)};
  return {};
}

std::string stateText(const BatteryView& b) {
  std::string s = view::stateWord(lookOf(b), b.alerts);
  if (linkDown(b) && b.hasReading) s += " \xC2\xB7 " + chrome::upper(ageText(b.ageS));
  return s;
}

}  // namespace

void WideUi::drawEmpty() {
  const int x = 290, y = 230, w = 700, h = 250;
  card(x, y, w, h);
  text(title(), "NO BATTERIES PAIRED", kW / 2, y + 80, skin_->text, 1);
  text(small(), "TAP TO PAIR", kW / 2, y + 140, skin_->accent, 1);
  addHit(0, kTop, kW, kBottom - kTop, Action::OpenPair);
}

// Two batteries: a tall card each.
void WideUi::drawPairOfCards(const Model& m) {
  if (skin_->hud) return hudPairOfCards(m);
  if (skin_->meter) return meterPairOfCards(m);
  if (skin_->nixie) return nixiePairOfCards(m);
  if (skin_->matrix) return matrixPairOfCards(m);
  constexpr int kCardW = (kW - 3 * kMargin) / 2, kPad = 28;
  for (int i = 0; i < 2; i++) {
    const BatteryView& b = m.batteries[i];
    const int cx = kMargin + i * (kCardW + kMargin), x = cx + kPad, w = kCardW - 2 * kPad;
    card(cx, kTop, kCardW, kBottom - kTop);
    addHit(cx, kTop, kCardW, kBottom - kTop, Action::OpenDetail, i);
    const int pw = pill(b, stateText(b), x + w, kTop + 18);
    text(title(), fit(title(), b.entry.name, w - pw - 16), x, kTop + 28, skin_->text);
    soc(b, m.blinkOn, x, kTop + 84, true);
    const Remaining t = remaining(b);
    if (t.label) {
      text(tag(), t.label, x + w, kTop + 120, skin_->label, 2);
      text(medium(), t.time, x + w, kTop + 150, skin_->text, 2);
    }
    battery(b, m, x, kTop + 220, w - 10, 72, false);
    for (int v = 0; v < 4; v++) value(b, m, v, x + v * (w + 12) / 4, kTop + 320);
    gfx_->fillRect(x, kTop + 400, w, 2, skin_->edge);
    // Up to 8 cells fit here; the battery's own screen shows them all.
    if (b.reading.cell_count <= 8 || !b.hasReading) cells(b, m, x, kTop + 420, w, 88, 2);
    stats(b, x, kTop + 520, w);
  }
}

// Three or four batteries: a 2x2 grid.
void WideUi::drawGrid(const Model& m) {
  if (skin_->hud) return hudGrid(m);
  if (skin_->meter) return meterGrid(m);
  if (skin_->nixie) return nixieGrid(m);
  if (skin_->matrix) return matrixRows(m);
  constexpr int kCardW = (kW - 3 * kMargin) / 2, kCardH = (kBottom - kTop - kMargin) / 2, kPad = 24;
  const int n = std::min<int>(m.batteries.size(), kMaxBatteries);
  for (int i = 0; i < kMaxBatteries; i++) {
    const int cx = kMargin + i % 2 * (kCardW + kMargin), cy = kTop + i / 2 * (kCardH + kMargin);
    const int x = cx + kPad, w = kCardW - 2 * kPad;
    card(cx, cy, kCardW, kCardH);
    if (i >= n) {
      text(small(), "EMPTY SLOT \xC2\xB7 TAP TO PAIR", cx + kCardW / 2, cy + kCardH / 2 - 9, skin_->grey, 1);
      addHit(cx, cy, kCardW, kCardH, Action::OpenPair);
      continue;
    }
    const BatteryView& b = m.batteries[i];
    addHit(cx, cy, kCardW, kCardH, Action::OpenDetail, i);
    const int pw = pill(b, stateText(b), x + w, cy + 14);
    text(title(), fit(title(), b.entry.name, w - pw - 16), x, cy + 24, skin_->text);
    soc(b, m.blinkOn, x, cy + 72, true);
    value(b, m, 0, x + 430, cy + 72);
    value(b, m, 2, x + 430, cy + 140);
    battery(b, m, x, cy + 206, w - 10, 46, false);
  }
}

void WideUi::neonBatteryPanel(const BatteryView& b, const Model& m, int width) {
  const BatteryReading& r = b.reading;
  const bool k = b.hasReading;
  card(kMargin, kTop, width, kBottom - kTop);
  battery(b, m, kMargin + 28, kTop + 40, 130, 488, true);
  const int x = kMargin + 190, right = kMargin + width - 24;
  text(title(), fit(title(), b.entry.name, right - x), x, kTop + 30, skin_->accent);
  int ix = x;
  if (k && r.full_ah > 0) ix += text(small(), fmt("%.1f / %.1f Ah", r.remaining_ah, r.full_ah), ix, kTop + 72, skin_->label) + 24;
  const view::Signal bt = view::bleSignal(b.rssi);
  text(small(), b.rssi < 0 ? fmt("BT %d dBm", b.rssi) : "BT --", ix, kTop + 72, bt == view::Signal::Good ? skin_->blue : skin_->level(bt));
  soc(b, m.blinkOn, x, kTop + 122, true);
  const std::string state = stateText(b);
  pill(b, state, x + textW(small(), state) + 36, kTop + 262);
  const Remaining t = remaining(b);
  if (t.label) {
    text(tag(), t.label, right, kTop + 262, skin_->label, 2);
    text(medium(), t.time, right, kTop + 284, skin_->text, 2);
  }
  gfx_->fillRect(x, kTop + 336, right - x, 2, skin_->edge);
  for (int v = 0; v < 4; v++) value(b, m, v, x + v % 2 * 210, kTop + 366 + v / 2 * 90);
}

// One battery: everything the BMS reports, on one screen.
void WideUi::drawDetail(const Model& m, int idx) {
  const BatteryView& b = m.batteries[idx];
  const BatteryReading& r = b.reading;
  const bool k = b.hasReading;
  const uint16_t col = linkDown(b) ? skin_->grey : skin_->matrix ? matrixColour(b) : skin_->text;

  const int leftW = skin_->meter ? 720 : skin_->nixie ? 740 : skin_->matrix ? 640 : 620;
  if (skin_->hud) hudGaugePanel(b, m, kMargin, kTop, leftW, kBottom - kTop);
  else if (skin_->meter) meterPanel(b, m, kMargin, kTop, leftW, kBottom - kTop);
  else if (skin_->nixie) nixiePanel(b, m, kMargin, kTop, leftW, kBottom - kTop);
  else if (skin_->matrix) matrixPanel(b, m, kMargin, kTop, leftW, kBottom - kTop);
  else neonBatteryPanel(b, m, leftW);

  constexpr int kPad = 24;
  const int cardX = kMargin * 2 + leftW, cardW = kW - kMargin - cardX;
  const int px = cardX + kPad, pw = cardW - 2 * kPad;
  card(cardX, kTop, cardW, kBottom - kTop);
  text(tag(), "CELLS", px, kTop + 26, skin_->label);
  const int n = k ? r.cell_count : 0;
  cells(b, m, px, kTop + 62, pw, 252, n > 16 ? 3 : n > 5 ? 2 : 1);
  stats(b, px, kTop + 322, pw);
  gfx_->fillRect(px, kTop + 358, pw, 2, skin_->edge);

  static const char* const kNames[] = {"T1", "T2", "T3", "T4", "MOS", "AMB"};
  static const int kIdx[] = {0, 1, 2, 3, 5, 4};  // temps_c holds T1..T4, ambient, MOS
  for (int i = 0; i < 6; i++) {
    const int tx = px + i * pw / 6;
    text(tag(), kNames[i], tx, kTop + 378, skin_->label);
    std::string temp = k ? fmt("%d\xC2\xB0%c", view::toUnit(r.temps_c[kIdx[i]], m.unit), view::unitLetter(m.unit)) : "--";
    if (k && skin_->matrix) temp.pop_back();  // no room for the unit in wide dots
    text(small(), temp, tx, kTop + 404, col);
  }
  gfx_->fillRect(px, kTop + 444, pw, 2, skin_->edge);
  text(tag(), "HEALTH", px, kTop + 470, skin_->label);
  text(medium(), k ? fmt("%u%%", r.soh_pct) : "--", px, kTop + 498, col);
  const int cyclesX = px + (skin_->nixie ? 116 : 150);  // clear of the button in its wide letters
  text(tag(), "CYCLES", cyclesX, kTop + 470, skin_->label);
  text(medium(), k ? std::to_string(r.cycles) : "--", cyclesX, kTop + 498, col);
  if (!m.demo) {
    const uint16_t c = m.confirmRemove ? skin_->red : skin_->label;
    button(px + pw - 220, kTop + 474, 220, 56, m.confirmRemove ? (skin_->matrix ? "CONFIRM?" : "CONFIRM REMOVE") : "REMOVE", Action::RemoveBattery, idx,
           m.confirmRemove ? skin_->red : skin_->edge, c);
  }
}

void WideUi::row(int x, int y, int w, const char* label, const std::string& value, Action down, Action up, int arg) {
  constexpr int kBtnW = 72, kBtnH = 52, kValueW = 140;
  text(small(), label, x, y + (kBtnH - small().cap) / 2, skin_->text);
  const bool cycles = down == up;  // a choice: one button that steps through it
  if (cycles) {
    button(x + w - 2 * kBtnW - kValueW, y, 2 * kBtnW + kValueW, kBtnH, value, up, arg, skin_->edge, skin_->accent);
    return;
  }
  button(x + w - 2 * kBtnW - kValueW, y, kBtnW, kBtnH, "-", down, arg);
  text(small(), value, x + w - kBtnW - kValueW / 2, y + (kBtnH - small().cap) / 2, skin_->accent, 1);
  button(x + w - kBtnW, y, kBtnW, kBtnH, "+", up, arg);
}

void WideUi::toggle(int x, int y, int w, const char* label, bool on, Action a) {
  text(small(), label, x, y + 17, skin_->text);
  button(x + w - 284, y, 284, 52, on ? "ON" : "OFF", a, 0, on ? skin_->green : skin_->edge, on ? skin_->green : skin_->grey);
}

void WideUi::drawSettings(const Model& m) {
  if (!m.settings) return;
  const Settings& s = *m.settings;
  constexpr int kCardW = (kW - 3 * kMargin) / 2, kPad = 24, kPitch = 58;
  const int lx = kMargin + kPad, rx = 2 * kMargin + kCardW + kPad, w = kCardW - 2 * kPad, y0 = kTop + 60;
  card(kMargin, kTop, kCardW, kBottom - kTop);
  card(2 * kMargin + kCardW, kTop, kCardW, kBottom - kTop);

  if (m.settingsPage == kPowerPage) {
    const OnBatterySettings& o = s.on_battery;
    const auto stepper = [&](int x, int i, const char* label, const std::string& value, PowerItem item) {
      row(x, y0 + i * kPitch, w, label, value, Action::PowerDown, Action::PowerUp, static_cast<int>(item));
    };
    text(tag(), "ON BATTERY", lx, kTop + 26, skin_->label);
    stepper(lx, 0, "Dim after", durationLabel(o.dim_after_s), PowerItem::DimBattery);
    stepper(lx, 1, "Sleep after", durationLabel(o.sleep_after_s), PowerItem::SleepBattery);
    stepper(lx, 2, "Read every", durationLabel(o.read_min * 60), PowerItem::ReadBattery);
    row(lx, y0 + 3 * kPitch, w, "Wake to read", o.wake_dim ? "DIMMED" : "DARK", Action::ToggleWakeScreen, Action::ToggleWakeScreen);
    stepper(lx, 4, "Tap to wake", fmt("%d mg", o.tap_mg), PowerItem::TapStrength);
    text(small(), "Higher needs a firmer tap", lx, y0 + 5 * kPitch + 10, skin_->label);
    text(tag(), "ON USB", rx, kTop + 26, skin_->label);
    stepper(rx, 0, "Dim after", durationLabel(s.display.dim_after_s), PowerItem::DimUsb);
    row(rx, y0 + kPitch, w, "Read every", fmt("%d min", s.interval_min), Action::IntervalDown, Action::IntervalUp);
    button(lx, y0 + 7 * kPitch + 10, (w - 16) / 2, 60, "BACK", Action::GoSettings, 0, skin_->accent, skin_->accent);
    return;
  }
  text(tag(), "MONITOR", lx, kTop + 26, skin_->label);
  row(lx, y0, w, "Read on USB", fmt("%d min", s.interval_min), Action::IntervalDown, Action::IntervalUp);
  row(lx, y0 + kPitch, w, "Brightness", fmt("%d%%", s.display.brightness_pct), Action::BrightnessDown, Action::BrightnessUp);
  row(lx, y0 + 2 * kPitch, w, "Theme", themeLabel(m.theme), Action::NextTheme, Action::NextTheme);
  row(lx, y0 + 3 * kPitch, w, "Temperature", std::string("\xC2\xB0") + view::unitLetter(m.unit), Action::ToggleTempUnit,
      Action::ToggleTempUnit);
  toggle(lx, y0 + 4 * kPitch, w, "MQTT", s.mqtt.enabled, Action::ToggleMqtt);
  toggle(lx, y0 + 5 * kPitch, w, "Alert sound", !s.mute, Action::ToggleMute);
  toggle(lx, y0 + 6 * kPitch, w, "Touch feedback", s.touch_feedback, Action::ToggleTouchFeedback);
  const int third = (w - 32) / 3, by = y0 + 7 * kPitch + 10;
  button(lx, by, third, 60, "PAIR", Action::OpenPair, 0, skin_->accent, skin_->accent);
  button(lx + third + 16, by, third, 60, "POWER", Action::OpenPower, 0, skin_->accent, skin_->accent);
  button(lx + 2 * (third + 16), by, third, 60, "NETWORK", Action::StartPortal, 0, skin_->accent, skin_->accent);

  const AlertLimits& l = s.alerts;
  text(tag(), "ALERT LIMITS", rx, kTop + 26, skin_->label);
  const struct { const char* label; std::string value; } limits[] = {
      {"Charge below", fmt("%d%%", l.soc_low_pct)},
      {"Cell below", fmt("%.2f V", l.cell_low_v)},
      {"Cell above", fmt("%.2f V", l.cell_high_v)},
      {skin_->matrix ? "Spread above" : "Cell spread above", fmt("%d mV", l.cell_spread_mv)},
      {skin_->matrix ? "Temp above" : "Temperature above", fmt("%d \xC2\xB0%c", view::toUnit(l.temp_high_c, m.unit), view::unitLetter(m.unit))},
      {"No reply after", fmt("%d polls", l.missed_polls)}};
  for (int i = 0; i < 6; i++)
    row(rx, y0 + i * kPitch, w, limits[i].label, limits[i].value, Action::LimitDown, Action::LimitUp, i);
  text(small(), "Firmware v" FW_VERSION, rx, by + 21, skin_->label);
  text(small(), m.ip.empty() ? "Offline" : m.ip, rx + w, by + 21, skin_->label, 2);
}

void WideUi::drawPair(const Model& m) {
  const int paired = m.settings ? static_cast<int>(m.settings->batteries.size()) : 0;
  const bool full = paired >= kMaxBatteries;
  card(kMargin, kTop, kW - 2 * kMargin, kBottom - kTop);
  const int x = kMargin + 24, w = kW - 2 * kMargin - 48;
  button(x, kTop + 20, 200, 60, "SCAN", Action::StartScan, 0, skin_->accent, skin_->accent);
  button(x + 220, kTop + 20, 260, 60, m.showAll ? "SHOW ECO ONLY" : "SHOW ALL", Action::ToggleShowAll);
  text(small(), full ? fmt("%d of %d paired: remove one first", paired, kMaxBatteries) : fmt("%d of %d paired", paired, kMaxBatteries),
       x + w, kTop + 41, full ? skin_->amber : skin_->label, 2);
  int y = kTop + 104;
  if (!m.status.busy.empty() || !m.scanned || m.found.empty()) {
    text(small(), !m.status.busy.empty() ? "Looking for batteries..."
                  : !m.scanned           ? "Tap SCAN to look for batteries nearby."
                                         : "Nothing found. Is the battery in range?",
         kW / 2, y + 160, skin_->label, 1);
    return;
  }
  constexpr int kRowH = 56, kPitch = 62;
  const size_t shown = std::min<size_t>(m.found.size(), 7);
  for (size_t i = 0; i < shown; i++, y += kPitch) {
    const FoundDevice& f = m.found[i];
    const bool saved = m.settings && m.settings->findBattery(f.mac) >= 0;
    gfx_->fillRoundRect(x, y, w, kRowH, 10, skin_->button);
    const int cap = y + (kRowH - small().cap) / 2;
    text(small(), fit(small(), f.name.empty() ? "(no name)" : f.name, 380), x + 20, cap, f.eco ? skin_->text : skin_->label);
    text(small(), f.mac, x + 430, cap, skin_->label);
    text(small(), fmt("%d dBm", f.rssi), x + 830, cap, skin_->level(view::bleSignal(f.rssi)));
    text(small(), saved ? "PAIRED" : "TAP TO ADD", x + w - 20, cap, saved ? skin_->green : full ? skin_->grey : skin_->accent, 2);
    if (!saved && !full) addHit(x, y, w, kPitch, Action::AddFound, static_cast<int>(i));
  }
  if (shown < m.found.size())
    text(tag(), fmt("+%d MORE WITH A WEAKER SIGNAL", static_cast<int>(m.found.size() - shown)), kW - 60, kBottom - 20, skin_->label, 2);
}

void WideUi::drawSetup(const Model& m) {
  const SetupView& v = m.status.setup;
  const bool home = v.mode == websetup::Mode::Home;
  card(kMargin, kTop, kW - 2 * kMargin, kBottom - kTop);
  constexpr int kSide = 496, kQx = 48, kQy = kTop + 30;
  gfx_->fillRect(kQx, kQy, kSide, kSide, TFT_WHITE);
  gfx_->qrcode(v.qr.c_str(), kQx + 16, kQy + 16, kSide - 32, 3);
  const int x = kQx + kSide + 56;
  text(title(), chrome::upper(setup::title(v.mode)), x, kTop + 44, skin_->accent);
  text(small(), home ? "Scan with your phone, or open" : "Scan to join, or join this network", x, kTop + 110, skin_->label);
  text(medium(), home ? v.address : std::string(websetup::kHotspotName), x, kTop + 144, skin_->text);
  text(small(), home ? "Code" : "Password", x, kTop + 222, skin_->label);
  text(big(), websetup::groupCode(v.secret), x, kTop + 256, skin_->text);
  if (!home) text(small(), "Then open " + v.address, x, kTop + 344, skin_->label);
  text(small(), "Closes in " + websetup::countdown(v.msLeft), x, kBottom - 50, skin_->label);
}

}  // namespace bms::ui::wide
