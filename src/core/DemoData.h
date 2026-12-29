#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "AlertEngine.h"
#include "BatteryReading.h"
#include "Settings.h"
#include "WebSetup.h"

namespace bms {

struct DemoBattery {
  BatteryEntry entry;
  bool hasReading = true;
  bool stale = false;
  BatteryReading reading;
  AlertState alerts;
  int8_t rssi = 0;
  uint32_t ageS = 30;
};

// n is clamped to 0..4 (0: none, the empty state). In order: charging 87 %, discharging 42 %, low 15 % (SOC alert),
// no link.
std::vector<DemoBattery> demoBatteries(int n);

// A `demo` console command; args[0] is "demo". Every form is for this boot only and saves nothing.
struct DemoCommand {
  enum class Kind : uint8_t {
    Usage,      // not understood: print the usage
    Batteries,  // demo <0-4>
    Off,        // demo off
    Theme,      // demo theme <hud|neon|classic|meter|nixie|matrix|off>
    Unit,       // demo unit <C|F|off> (either case)
    Banner,     // demo banner <on|home|off>
    Pulse,      // demo pulse <0-255|off>
  };
  Kind kind = Kind::Usage;
  int count = 0;                 // Batteries
  bool off = false;              // Theme, Unit, Banner, Pulse: `off` ends the override
  ThemeId theme = ThemeId::Hud;  // Theme
  TempUnit unit = TempUnit::C;   // Unit
  int pulse = 0;                 // Pulse: 0 unlit .. 255 fully lit
  websetup::Mode banner = websetup::Mode::Off;  // Banner: on = Hotspot, home = Home, off = Off
};
DemoCommand parseDemoCommand(const std::vector<std::string>& args);

// `demo banner`: the setup screen's placeholder secret. Not the real one: the real one is random for each opening.
constexpr const char* kDemoPortalPassword = "00000000";
constexpr const char* kDemoSetupAddress = "192.168.1.50";

// What the setup screen shows. secret: the home code or the hotspot password (on screen only).
struct SetupView {
  websetup::Mode mode = websetup::Mode::Off;
  std::string qr;       // the QR code's text
  std::string address;  // home: the Core2's IP; hotspot: websetup::kHotspotAddress
  std::string secret;
  uint32_t msLeft = 0;
};
// From the open portal, or, when demo != Off (`demo banner on|home`), placeholders for that mode:
// secret kDemoPortalPassword, address kDemoSetupAddress (home), msLeft 600000. Placeholders never carry a real secret.
SetupView setupView(websetup::Mode portalMode, const std::string& ip, const std::string& secret, uint32_t msLeft,
                    websetup::Mode demo);

}  // namespace bms
