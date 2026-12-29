#include <unity.h>
#include <string>
#include <vector>
#include "core/DemoData.h"
#include "core/ViewMath.h"

using namespace bms;

void setUp() {}
void tearDown() {}

void test_count_is_clamped() {
  TEST_ASSERT_EQUAL(0, demoBatteries(0).size());  // demo 0: the empty state
  TEST_ASSERT_EQUAL(0, demoBatteries(-2).size());
  TEST_ASSERT_EQUAL(3, demoBatteries(3).size());
  TEST_ASSERT_EQUAL(4, demoBatteries(9).size());
}

void test_states_cover_the_mockup() {
  auto d = demoBatteries(4);
  TEST_ASSERT_TRUE(d[0].reading.current_a > 0);
  TEST_ASSERT_TRUE(d[1].reading.current_a < 0);
  TEST_ASSERT_TRUE(d[2].alerts.isActive(AlertKind::SocLow));
  TEST_ASSERT_TRUE(d[3].stale);
  TEST_ASSERT_EQUAL(720, d[3].ageS);
  for (const auto& b : d) {
    TEST_ASSERT_EQUAL(4, b.reading.cell_count);
    TEST_ASSERT_TRUE(b.rssi < 0);
  }
  TEST_ASSERT_EQUAL_STRING("DEMO1", d[0].entry.name.c_str());
}

void test_demo_looks() {
  using view::Look;
  auto d = demoBatteries(4);
  const Look want[] = {Look::Charging, Look::Discharging, Look::Alert, Look::Stale};
  for (size_t i = 0; i < 4; i++)
    TEST_ASSERT_TRUE(view::look(d[i].hasReading, d[i].stale, d[i].alerts, d[i].reading.current_a) == want[i]);
  TEST_ASSERT_EQUAL_STRING("LOW", view::lookLabel(Look::Alert, d[2].alerts));
}

using Kind = DemoCommand::Kind;

DemoCommand parse(std::vector<std::string> words) {
  words.insert(words.begin(), "demo");  // console Args: [0] is the command name
  return parseDemoCommand(words);
}

void assertKind(Kind want, const DemoCommand& c) {
  TEST_ASSERT_EQUAL(static_cast<int>(want), static_cast<int>(c.kind));
}

void test_parse_batteries_and_off() {
  for (int n = 0; n <= 4; n++) {
    const DemoCommand c = parse({std::to_string(n)});
    assertKind(Kind::Batteries, c);
    TEST_ASSERT_EQUAL(n, c.count);
  }
  assertKind(Kind::Off, parse({"off"}));
  assertKind(Kind::Usage, parse({}));
  assertKind(Kind::Usage, parse({"5"}));
  assertKind(Kind::Usage, parse({"-1"}));
  assertKind(Kind::Usage, parse({"10"}));
  assertKind(Kind::Usage, parse({"x"}));
  assertKind(Kind::Usage, parse({"on"}));
}

void test_parse_theme() {
  const ThemeId ids[] = {ThemeId::Hud, ThemeId::Neon, ThemeId::Meter, ThemeId::Nixie, ThemeId::Matrix};
  for (ThemeId id : ids) {
    const DemoCommand c = parse({"theme", themeName(id)});
    assertKind(Kind::Theme, c);
    TEST_ASSERT_FALSE(c.off);
    TEST_ASSERT_EQUAL(static_cast<int>(id), static_cast<int>(c.theme));
  }
  const DemoCommand off = parse({"theme", "off"});
  assertKind(Kind::Theme, off);
  TEST_ASSERT_TRUE(off.off);
  assertKind(Kind::Usage, parse({"theme"}));
  assertKind(Kind::Usage, parse({"theme", "blue"}));
  assertKind(Kind::Usage, parse({"theme", "classic"}));  // removed
}

void test_parse_unit() {
  const DemoCommand f = parse({"unit", "F"});
  assertKind(Kind::Unit, f);
  TEST_ASSERT_FALSE(f.off);
  TEST_ASSERT_EQUAL(static_cast<int>(TempUnit::F), static_cast<int>(f.unit));
  TEST_ASSERT_EQUAL(static_cast<int>(TempUnit::F), static_cast<int>(parse({"unit", "f"}).unit));
  TEST_ASSERT_EQUAL(static_cast<int>(TempUnit::C), static_cast<int>(parse({"unit", "C"}).unit));
  TEST_ASSERT_EQUAL(static_cast<int>(TempUnit::C), static_cast<int>(parse({"unit", "c"}).unit));
  const DemoCommand off = parse({"unit", "off"});
  assertKind(Kind::Unit, off);
  TEST_ASSERT_TRUE(off.off);
  assertKind(Kind::Usage, parse({"unit"}));
  assertKind(Kind::Usage, parse({"unit", "K"}));
}

void test_parse_banner() {
  const DemoCommand on = parse({"banner", "on"});
  assertKind(Kind::Banner, on);
  TEST_ASSERT_FALSE(on.off);
  const DemoCommand off = parse({"banner", "off"});
  assertKind(Kind::Banner, off);
  TEST_ASSERT_TRUE(off.off);
  const DemoCommand home = parse({"banner", "home"});
  assertKind(Kind::Banner, home);
  TEST_ASSERT_FALSE(home.off);
  TEST_ASSERT_EQUAL(static_cast<int>(websetup::Mode::Home), static_cast<int>(home.banner));
  TEST_ASSERT_EQUAL(static_cast<int>(websetup::Mode::Hotspot), static_cast<int>(on.banner));
  TEST_ASSERT_EQUAL(static_cast<int>(websetup::Mode::Off), static_cast<int>(off.banner));
  assertKind(Kind::Usage, parse({"banner"}));
  assertKind(Kind::Usage, parse({"banner", "1"}));
}

void test_parse_pulse() {
  const int levels[] = {0, 7, 96, 255};
  for (int level : levels) {
    const DemoCommand c = parse({"pulse", std::to_string(level)});
    assertKind(Kind::Pulse, c);
    TEST_ASSERT_FALSE(c.off);
    TEST_ASSERT_EQUAL(level, c.pulse);
  }
  const DemoCommand off = parse({"pulse", "off"});
  assertKind(Kind::Pulse, off);
  TEST_ASSERT_TRUE(off.off);
  assertKind(Kind::Usage, parse({"pulse"}));
  assertKind(Kind::Usage, parse({"pulse", "256"}));
  assertKind(Kind::Usage, parse({"pulse", "-1"}));
  assertKind(Kind::Usage, parse({"pulse", "12x"}));
  assertKind(Kind::Usage, parse({"pulse", ""}));
  assertKind(Kind::Usage, parse({"pulse", "00000000255"}));  // too long, though it reads as 255
}

void test_setup_view() {
  using websetup::Mode;
  const std::string real = "fake-secret";  // a made-up stand-in for the portal's random code or password
  const std::string realIp = "10.9.8.7";
  SetupView v = setupView(Mode::Off, "", "", 0, Mode::Off);
  TEST_ASSERT_EQUAL(static_cast<int>(Mode::Off), static_cast<int>(v.mode));
  TEST_ASSERT_TRUE(v.qr.empty());
  TEST_ASSERT_TRUE(v.secret.empty());

  v = setupView(Mode::Home, realIp, real, 5000, Mode::Off);
  TEST_ASSERT_EQUAL(static_cast<int>(Mode::Home), static_cast<int>(v.mode));
  TEST_ASSERT_EQUAL_STRING(websetup::homeUrl(realIp, real).c_str(), v.qr.c_str());
  TEST_ASSERT_EQUAL_STRING(realIp.c_str(), v.address.c_str());
  TEST_ASSERT_EQUAL_STRING(real.c_str(), v.secret.c_str());
  TEST_ASSERT_EQUAL(5000, static_cast<int>(v.msLeft));

  v = setupView(Mode::Hotspot, "", real, 5000, Mode::Off);
  TEST_ASSERT_EQUAL(static_cast<int>(Mode::Hotspot), static_cast<int>(v.mode));
  TEST_ASSERT_EQUAL_STRING(websetup::wifiQr(websetup::kHotspotName, real).c_str(), v.qr.c_str());
  TEST_ASSERT_EQUAL_STRING("192.168.4.1", v.address.c_str());
  TEST_ASSERT_EQUAL_STRING(real.c_str(), v.secret.c_str());
}

void test_setup_view_demo_never_shows_real_values() {
  using websetup::Mode;
  const std::string real = "fake-secret";
  const std::string realIp = "10.9.8.7";
  SetupView v = setupView(Mode::Home, realIp, real, 5000, Mode::Home);
  TEST_ASSERT_EQUAL(static_cast<int>(Mode::Home), static_cast<int>(v.mode));
  TEST_ASSERT_EQUAL_STRING("00000000", v.secret.c_str());
  TEST_ASSERT_EQUAL_STRING("192.168.1.50", v.address.c_str());
  TEST_ASSERT_EQUAL_STRING("http://192.168.1.50/?code=00000000", v.qr.c_str());
  TEST_ASSERT_EQUAL(600000, static_cast<int>(v.msLeft));
  TEST_ASSERT_TRUE(v.qr.find(real) == std::string::npos && v.qr.find(realIp) == std::string::npos);

  v = setupView(Mode::Off, "", "", 0, Mode::Hotspot);
  TEST_ASSERT_EQUAL(static_cast<int>(Mode::Hotspot), static_cast<int>(v.mode));
  TEST_ASSERT_EQUAL_STRING(kDemoPortalPassword, v.secret.c_str());
  TEST_ASSERT_EQUAL_STRING("192.168.4.1", v.address.c_str());
  TEST_ASSERT_EQUAL_STRING(websetup::wifiQr(websetup::kHotspotName, kDemoPortalPassword).c_str(), v.qr.c_str());
  TEST_ASSERT_EQUAL(600000, static_cast<int>(v.msLeft));

  v = setupView(Mode::Hotspot, "", real, 5000, Mode::Hotspot);
  TEST_ASSERT_TRUE(v.qr.find(real) == std::string::npos);
  TEST_ASSERT_EQUAL_STRING(kDemoPortalPassword, v.secret.c_str());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_count_is_clamped);
  RUN_TEST(test_states_cover_the_mockup);
  RUN_TEST(test_demo_looks);
  RUN_TEST(test_parse_batteries_and_off);
  RUN_TEST(test_parse_theme);
  RUN_TEST(test_parse_unit);
  RUN_TEST(test_parse_banner);
  RUN_TEST(test_parse_pulse);
  RUN_TEST(test_setup_view);
  RUN_TEST(test_setup_view_demo_never_shows_real_values);
  return UNITY_END();
}
