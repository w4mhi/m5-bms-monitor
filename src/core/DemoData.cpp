#include "DemoData.h"
#include <algorithm>
#include <initializer_list>
#include <string>

namespace bms {
namespace {

DemoBattery make(int i, float v, float a, uint8_t soc, int8_t temp, int8_t rssi) {
  DemoBattery d;
  d.entry.name = "DEMO" + std::to_string(i);
  d.entry.mac = "de:00:00:00:00:0" + std::to_string(i);
  BatteryReading& r = d.reading;
  r.voltage_v = v;
  r.current_a = a;
  r.power_w = v * a;
  r.soc_pct = soc;
  r.soh_pct = 100;
  r.full_ah = 100.0f;
  r.remaining_ah = static_cast<float>(soc);
  r.cycles = static_cast<uint16_t>(12 * i);
  r.temps_c.fill(temp);
  r.temps_c[4] = static_cast<int8_t>(temp - 3);  // ambient
  r.cell_count = 4;
  const uint16_t mv = static_cast<uint16_t>(v * 250.0f);  // v / 4 cells, in mV
  r.cells_mv[0] = mv;
  r.cells_mv[1] = static_cast<uint16_t>(mv + 9);
  r.cells_mv[2] = static_cast<uint16_t>(mv + 4);
  r.cells_mv[3] = static_cast<uint16_t>(mv - 6);
  d.rssi = rssi;
  return d;
}

}  // namespace

std::vector<DemoBattery> demoBatteries(int n) {
  n = std::max(0, std::min(4, n));
  std::vector<DemoBattery> all;
  all.push_back(make(1, 13.28f, 4.20f, 87, 26, -67));
  all.push_back(make(2, 12.91f, -6.80f, 42, 27, -79));
  DemoBattery low = make(3, 12.78f, -2.10f, 15, 23, -90);
  low.alerts.active[static_cast<size_t>(AlertKind::SocLow)] = true;
  all.push_back(low);
  DemoBattery lost = make(4, 13.05f, 0.0f, 64, 24, -91);
  lost.stale = true;
  lost.ageS = 720;
  lost.alerts.missed = 1;
  all.push_back(lost);
  all.resize(static_cast<size_t>(n));
  return all;
}

DemoCommand parseDemoCommand(const std::vector<std::string>& args) {
  using Kind = DemoCommand::Kind;
  DemoCommand c;
  const std::string w = args.size() > 1 ? args[1] : "";
  const std::string v = args.size() > 2 ? args[2] : "";
  if (w.size() == 1 && w[0] >= '0' && w[0] <= '4') {
    c.kind = Kind::Batteries;
    c.count = w[0] - '0';
  } else if (w == "off") {
    c.kind = Kind::Off;
  } else if (w == "theme") {
    c.off = v == "off";
    if (c.off) c.kind = Kind::Theme;
    for (ThemeId t : {ThemeId::Hud, ThemeId::Neon, ThemeId::Classic, ThemeId::Meter, ThemeId::Nixie, ThemeId::Matrix}) {
      if (v == themeName(t)) {
        c.kind = Kind::Theme;
        c.theme = t;
      }
    }
  } else if (w == "unit") {
    c.off = v == "off";
    if (c.off || v == "C" || v == "c" || v == "F" || v == "f") c.kind = Kind::Unit;
    c.unit = v == "F" || v == "f" ? TempUnit::F : TempUnit::C;
  } else if (w == "banner") {
    c.off = v == "off";
    if (c.off || v == "on" || v == "home") c.kind = Kind::Banner;
    if (v == "on") c.banner = websetup::Mode::Hotspot;
    if (v == "home") c.banner = websetup::Mode::Home;
  } else if (w == "pulse") {
    c.off = v == "off";
    const bool digits = !v.empty() && v.size() <= 3 && std::all_of(v.begin(), v.end(), [](char ch) {
      return ch >= '0' && ch <= '9';
    });
    if (digits)
      for (char ch : v) c.pulse = c.pulse * 10 + (ch - '0');
    if (c.off || (digits && c.pulse <= 255)) c.kind = Kind::Pulse;
  }
  return c;
}

SetupView setupView(websetup::Mode portalMode, const std::string& ip, const std::string& secret, uint32_t msLeft,
                    websetup::Mode demo) {
  using websetup::Mode;
  SetupView v;
  v.mode = demo != Mode::Off ? demo : portalMode;
  if (v.mode == Mode::Off) return v;
  const bool placeholder = demo != Mode::Off;
  v.secret = placeholder ? kDemoPortalPassword : secret;
  v.msLeft = placeholder ? 600000 : msLeft;
  if (v.mode == Mode::Home) {
    v.address = placeholder ? kDemoSetupAddress : ip;
    v.qr = websetup::homeUrl(v.address, v.secret);
  } else {
    v.address = websetup::kHotspotAddress;
    v.qr = websetup::wifiQr(websetup::kHotspotName, v.secret);
  }
  return v;
}

}  // namespace bms
