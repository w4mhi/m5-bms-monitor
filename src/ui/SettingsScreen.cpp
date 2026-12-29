#include <M5Unified.h>
#include "core/ViewMath.h"
#include "ui/Ui.h"

namespace bms::ui {

void Ui::drawSettings(const Model& m) {
  lgfx::LovyanGFX& c = *gfx_;
  if (!m.settings) return;
  const Settings& s = *m.settings;
  int y = top_ + 4;
  if (m.settingsPage == 0) {
    stepperRow(y, "Interval", fmt("%d min", s.interval_min), Action::IntervalDown, Action::IntervalUp);
    y += 34;
    stepperRow(y, "Brightness", fmt("%d%%", s.display.brightness_pct), Action::BrightnessDown, Action::BrightnessUp);
    y += 34;
    // The theme on screen: the setting, or a demo theme while one is set (Action::NextTheme steps from it).
    stepperRow(y, "Theme", themeLabel(m.theme), Action::NextTheme, Action::NextTheme);
    y += 34;
    // The unit on screen: the setting, or a demo unit while one is set (Action::ToggleTempUnit steps from it).
    stepperRow(y, "Temperature", std::string(1, view::unitLetter(unitOf(m))), Action::ToggleTempUnit,
               Action::ToggleTempUnit);
    y += 38;
    c.setFont(pal_->note);
    c.setTextColor(pal_->muted);
    c.setTextDatum(top_left);
    const auto line = [&](const char* format) {
      return fmt(format, m.status.nextPollS / 60, m.status.nextPollS % 60, m.ip.empty() ? "offline" : m.ip.c_str());
    };
    std::string note = line("Next reading %d:%02d   %s");
    if (c.textWidth(note.c_str()) > 304) note = line("Next %d:%02d %s");
    c.drawString(note.c_str(), 8, y);
    if (!pal_->squareButtons) button(216, y + 18, 100, 28, "More", Action::SettingsNextPage);  // HUD: NEXT on the bar
    return;
  }
  toggleRow(y, "MQTT", s.mqtt.enabled, Action::ToggleMqtt);
  y += 34;
  toggleRow(y, "Alert sound", !s.mute, Action::ToggleMute);
  y += 34;
  button(4, y, 100, 32, "Pair", Action::OpenPair);
  button(110, y, 100, 32, "Alerts", Action::OpenAlerts);
  button(216, y, 100, 32, "Network", Action::StartPortal);
  y += 38;
  c.setFont(pal_->note);
  c.setTextColor(pal_->muted);
  c.setTextDatum(top_left);
  c.drawString(fmt("v%s", FW_VERSION).c_str(), 8, y);
  if (!pal_->squareButtons) button(216, y + 18, 100, 28, "Back", Action::SettingsNextPage);  // HUD: NEXT on the bar
}

void Ui::drawAlerts(const Model& m) {
  if (!m.settings) return;
  const AlertLimits& l = m.settings->alerts;
  const TempUnit unit = unitOf(m);
  int y = top_ + 2;
  stepperRow(y, "SOC low", fmt("< %d %%", l.soc_low_pct), Action::LimitDown, Action::LimitUp, 0, 28);
  y += 32;
  stepperRow(y, "Cell low", fmt("< %.2f V", l.cell_low_v), Action::LimitDown, Action::LimitUp, 1, 28);
  y += 32;
  stepperRow(y, "Cell high", fmt("> %.2f V", l.cell_high_v), Action::LimitDown, Action::LimitUp, 2, 28);
  y += 32;
  stepperRow(y, "Spread", fmt("> %d mV", l.cell_spread_mv), Action::LimitDown, Action::LimitUp, 3, 28);
  y += 32;
  stepperRow(y, "Temp high", fmt("> %d %c", view::toUnit(l.temp_high_c, unit), view::unitLetter(unit)), Action::LimitDown,
             Action::LimitUp, 4, 28);
  y += 32;
  stepperRow(y, "No reply", fmt("%d polls", l.missed_polls), Action::LimitDown, Action::LimitUp, 5, 28);
}

}  // namespace bms::ui
