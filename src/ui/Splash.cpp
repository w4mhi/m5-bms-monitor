#include "ui/Splash.h"
#include "ui/Neon.h"
#include "ui/NeonFonts.h"
#include "ui/splash/splash_logo.h"

namespace bms::ui::splash {

namespace {
constexpr const char* kCallsign = "W4MHI";
constexpr uint16_t kCallsignColor = 0x0479;  // #058CC9
constexpr uint16_t kStatusColor = 0x8C72;
}  // namespace

void drawLogo(lgfx::LovyanGFX& g) {
  g.fillScreen(0x0000);
  g.drawPng(kSplashLogo, sizeof(kSplashLogo), (320 - kSplashLogoW) / 2, 22);  // ends at y 214, above the status strip

  const lgfx::IFont* title = neon::titleFont();
  neon::text(g, title, kCallsign, 314 - neon::textW(g, title, kCallsign), 3, kCallsignColor);
}

void drawStatus(lgfx::LovyanGFX& g, const std::string& status) {
  g.fillRect(0, kStatusTop, g.width(), kStatusBottom - kStatusTop, 0x0000);
  const std::string line = status.empty() ? "v" FW_VERSION : status + " \xC2\xB7 v" FW_VERSION;
  const lgfx::IFont* small = neon::smallFont();
  neon::text(g, small, line, 160 - neon::textW(g, small, line) / 2, 220, kStatusColor);
}

void draw(lgfx::LovyanGFX& g, const std::string& status) {
  drawLogo(g);
  drawStatus(g, status);
}

}  // namespace bms::ui::splash
