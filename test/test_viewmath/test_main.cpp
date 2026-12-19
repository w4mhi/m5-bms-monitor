#include <unity.h>
#include "core/ViewMath.h"

using namespace bms;
using namespace bms::view;

void setUp() {}
void tearDown() {}

static BatteryReading r(float amps, float remaining, float full) {
  BatteryReading x;
  x.current_a = amps;
  x.remaining_ah = remaining;
  x.full_ah = full;
  return x;
}

void test_flow_threshold() {
  TEST_ASSERT_TRUE(flow(0.10f) == Flow::Charging);
  TEST_ASSERT_TRUE(flow(0.09f) == Flow::Idle);
  TEST_ASSERT_TRUE(flow(-0.09f) == Flow::Idle);
  TEST_ASSERT_TRUE(flow(-0.10f) == Flow::Discharging);
}

void test_look_priority() {
  AlertState none;
  AlertState low;
  low.active[static_cast<size_t>(AlertKind::SocLow)] = true;
  AlertState noReply;
  noReply.active[static_cast<size_t>(AlertKind::NoReply)] = true;
  TEST_ASSERT_TRUE(look(false, false, none, 0) == Look::Waiting);
  TEST_ASSERT_TRUE(look(false, true, none, 0) == Look::Stale);
  TEST_ASSERT_TRUE(look(true, true, noReply, 0) == Look::Alert);
  TEST_ASSERT_TRUE(look(true, true, low, 0) == Look::Stale);  // a stale reading's alerts are old
  TEST_ASSERT_TRUE(look(true, false, low, 5) == Look::Alert);
  TEST_ASSERT_TRUE(look(true, false, none, 5) == Look::Charging);
  TEST_ASSERT_TRUE(look(true, false, none, -5) == Look::Discharging);
  TEST_ASSERT_TRUE(look(true, false, none, 0) == Look::Idle);
  TEST_ASSERT_TRUE(look(false, true, noReply, 0) == Look::Alert);  // stale and unanswered, never read
}

void test_look_labels() {
  AlertState a;
  TEST_ASSERT_EQUAL_STRING("CHG", lookLabel(Look::Charging, a));
  TEST_ASSERT_EQUAL_STRING("DIS", lookLabel(Look::Discharging, a));
  TEST_ASSERT_EQUAL_STRING("IDLE", lookLabel(Look::Idle, a));
  TEST_ASSERT_EQUAL_STRING("NO LINK", lookLabel(Look::Stale, a));
  TEST_ASSERT_EQUAL_STRING("WAITING", lookLabel(Look::Waiting, a));
  a.active[static_cast<size_t>(AlertKind::TempHigh)] = true;
  TEST_ASSERT_EQUAL_STRING("TEMP", lookLabel(Look::Alert, a));
  a.active[static_cast<size_t>(AlertKind::CellSpread)] = true;
  TEST_ASSERT_EQUAL_STRING("CELL", lookLabel(Look::Alert, a));
  a.active[static_cast<size_t>(AlertKind::SocLow)] = true;
  TEST_ASSERT_EQUAL_STRING("LOW", lookLabel(Look::Alert, a));
  a.active[static_cast<size_t>(AlertKind::NoReply)] = true;
  TEST_ASSERT_EQUAL_STRING("NO REPLY", lookLabel(Look::Alert, a));
}

void test_estimates() {
  // 13 Ah to go at 4.2 A = 185.7 min -> 186
  Estimate e = estimate(r(4.2f, 87.0f, 100.0f));
  TEST_ASSERT_TRUE(e.kind == Estimate::Kind::Full);
  TEST_ASSERT_EQUAL(186, e.minutes);
  TEST_ASSERT_EQUAL_STRING("FULL IN 3h 06m", estimateText(e).c_str());
  TEST_ASSERT_EQUAL_STRING("3h06m", estimateShort(e).c_str());
  TEST_ASSERT_EQUAL_STRING("03:06", clockText(e).c_str());
  // 42 Ah at 6.8 A = 370.6 min -> 371
  e = estimate(r(-6.8f, 42.0f, 100.0f));
  TEST_ASSERT_TRUE(e.kind == Estimate::Kind::Left);
  TEST_ASSERT_EQUAL_STRING("LEFT 6h 11m", estimateText(e).c_str());
  TEST_ASSERT_EQUAL_STRING("IDLE", estimateText(estimate(r(0.0f, 50.0f, 100.0f))).c_str());
  TEST_ASSERT_EQUAL_STRING("--", estimateText(estimate(r(2.0f, 10.0f, 0.0f))).c_str());
  e = estimate(r(-0.1f, 99.0f, 100.0f));  // 990 h
  TEST_ASSERT_EQUAL_STRING("LEFT >99h", estimateText(e).c_str());
  TEST_ASSERT_EQUAL_STRING(">99h", clockText(e).c_str());
}

void test_estimate_idle_and_unknown() {
  const Estimate idle = estimate(r(0.0f, 50.0f, 100.0f));
  const Estimate unknown = estimate(r(2.0f, 10.0f, 0.0f));
  TEST_ASSERT_TRUE(idle.kind == Estimate::Kind::Idle);
  TEST_ASSERT_TRUE(unknown.kind == Estimate::Kind::Unknown);
  TEST_ASSERT_EQUAL_STRING("IDLE", estimateShort(idle).c_str());
  TEST_ASSERT_EQUAL_STRING("--", estimateShort(unknown).c_str());
  TEST_ASSERT_EQUAL_STRING("IDLE", clockText(idle).c_str());
  TEST_ASSERT_EQUAL_STRING("--", clockText(unknown).c_str());
}

void test_full_while_charging() {
  // Already full but still taking current: no "0h 00m" countdown.
  Estimate e = estimate(r(3.0f, 100.0f, 100.0f));
  TEST_ASSERT_TRUE(e.kind == Estimate::Kind::Full);
  TEST_ASSERT_EQUAL(0, e.minutes);
  TEST_ASSERT_EQUAL_STRING("FULL", estimateText(e).c_str());
  TEST_ASSERT_EQUAL_STRING("FULL", estimateShort(e).c_str());
  TEST_ASSERT_EQUAL_STRING("FULL", clockText(e).c_str());
  // One minute to go still counts down.
  e = estimate(r(6.0f, 99.9f, 100.0f));
  TEST_ASSERT_EQUAL(1, e.minutes);
  TEST_ASSERT_EQUAL_STRING("FULL IN 0h 01m", estimateText(e).c_str());
  TEST_ASSERT_EQUAL_STRING("00:01", clockText(e).c_str());
}

void test_net_text() {
  TEST_ASSERT_EQUAL_STRING("NET --", netText({}).c_str());
  TEST_ASSERT_EQUAL_STRING("NET -32.0 W", netText({55.8f, -87.8f}).c_str());
  TEST_ASSERT_EQUAL_STRING("NET +12.5 W", netText({12.5f}).c_str());
  TEST_ASSERT_EQUAL_STRING("NET +0.0 W", netText({0.01f, -0.02f}).c_str());
}

void test_temperatures() {
  BatteryReading x;
  x.temps_c = {22, 26, 24, 25, 40, 41};  // ambient and MOS are not cells
  TEST_ASSERT_EQUAL(26, hottestC(x));
  TEST_ASSERT_EQUAL(25, toUnit(25, TempUnit::C));
  TEST_ASSERT_EQUAL(77, toUnit(25, TempUnit::F));
  TEST_ASSERT_EQUAL(79, toUnit(26, TempUnit::F));  // 78.8
  TEST_ASSERT_EQUAL(-40, toUnit(-40, TempUnit::F));
  TEST_ASSERT_EQUAL(32, toUnit(0, TempUnit::F));
  TEST_ASSERT_EQUAL('F', unitLetter(TempUnit::F));
}

void test_shown_temperature() {
  BatteryReading x;
  x.temps_c = {22, 26, 24, 25, 28, 61};  // hot MOSFET (index 5), cells normal
  TEST_ASSERT_EQUAL(26, shownTempC(x, false));
  TEST_ASSERT_EQUAL(61, shownTempC(x, true));  // the alert fired on the MOSFET: show it
  x.temps_c = {22, 26, 24, 25, 28, 20};
  TEST_ASSERT_EQUAL(28, shownTempC(x, true));  // ambient counts too
  x.temps_c = {-5, -7, -6, -9, -8, -4};
  TEST_ASSERT_EQUAL(-4, shownTempC(x, true));
}

void test_signal_bands() {
  TEST_ASSERT_TRUE(wifiSignal(0) == Signal::None);
  TEST_ASSERT_TRUE(wifiSignal(-60) == Signal::Good);
  TEST_ASSERT_TRUE(wifiSignal(-61) == Signal::Fair);
  TEST_ASSERT_TRUE(wifiSignal(-72) == Signal::Fair);
  TEST_ASSERT_TRUE(wifiSignal(-73) == Signal::Poor);
  TEST_ASSERT_TRUE(bleSignal(-75) == Signal::Good);
  TEST_ASSERT_TRUE(bleSignal(-76) == Signal::Fair);
  TEST_ASSERT_TRUE(bleSignal(-88) == Signal::Fair);
  TEST_ASSERT_TRUE(bleSignal(-89) == Signal::Poor);
  TEST_ASSERT_TRUE(bleSignal(5) == Signal::None);
}

void test_device_battery_level() {
  TEST_ASSERT_EQUAL(static_cast<int>(Signal::None), static_cast<int>(deviceBatteryLevel(-1)));
  TEST_ASSERT_EQUAL(static_cast<int>(Signal::Good), static_cast<int>(deviceBatteryLevel(100)));
  TEST_ASSERT_EQUAL(static_cast<int>(Signal::Good), static_cast<int>(deviceBatteryLevel(50)));
  TEST_ASSERT_EQUAL(static_cast<int>(Signal::Fair), static_cast<int>(deviceBatteryLevel(49)));
  TEST_ASSERT_EQUAL(static_cast<int>(Signal::Fair), static_cast<int>(deviceBatteryLevel(20)));
  TEST_ASSERT_EQUAL(static_cast<int>(Signal::Poor), static_cast<int>(deviceBatteryLevel(19)));
  TEST_ASSERT_EQUAL(static_cast<int>(Signal::Poor), static_cast<int>(deviceBatteryLevel(0)));
}

void test_device_battery_text() {
  // The number with %, or "--" when the power chip read failed (-1), as every theme shows it.
  TEST_ASSERT_EQUAL_STRING("--", deviceBatteryText(-1).c_str());
  TEST_ASSERT_EQUAL_STRING("--", deviceBatteryText(-5).c_str());
  TEST_ASSERT_EQUAL_STRING("0%", deviceBatteryText(0).c_str());
  TEST_ASSERT_EQUAL_STRING("87%", deviceBatteryText(87).c_str());
  TEST_ASSERT_EQUAL_STRING("100%", deviceBatteryText(100).c_str());
}

void test_soc_level() {
  // Green at 50 % and up, amber below; red on any alert (SOC low included), grey while waiting or stale.
  TEST_ASSERT_TRUE(socLevel(Look::Idle, 100) == Signal::Good);
  TEST_ASSERT_TRUE(socLevel(Look::Discharging, 50) == Signal::Good);
  TEST_ASSERT_TRUE(socLevel(Look::Charging, 49) == Signal::Fair);
  TEST_ASSERT_TRUE(socLevel(Look::Discharging, 21) == Signal::Fair);
  TEST_ASSERT_TRUE(socLevel(Look::Alert, 18) == Signal::Poor);
  TEST_ASSERT_TRUE(socLevel(Look::Alert, 95) == Signal::Poor);  // a CELL or TEMP alert on a full battery
  TEST_ASSERT_TRUE(socLevel(Look::Stale, 80) == Signal::None);
  TEST_ASSERT_TRUE(socLevel(Look::Waiting, 0) == Signal::None);
}

void test_segments() {
  TEST_ASSERT_EQUAL(0, litSegments(0, 20));
  TEST_ASSERT_EQUAL(1, litSegments(1, 20));
  TEST_ASSERT_EQUAL(17, litSegments(87, 20));
  TEST_ASSERT_EQUAL(20, litSegments(100, 20));
  TEST_ASSERT_EQUAL(12, litSegments(250, 12));
}

void test_pulse_segment() {
  TEST_ASSERT_EQUAL(8, pulseSegment(true, false, 2.0f, 87, 10));    // first unlit segment
  TEST_ASSERT_EQUAL(0, pulseSegment(true, false, 2.0f, 0, 10));
  TEST_ASSERT_EQUAL(-1, pulseSegment(true, false, 2.0f, 100, 10));  // all lit: nothing to pulse
  TEST_ASSERT_EQUAL(-1, pulseSegment(true, false, 0.0f, 50, 10));   // idle
  TEST_ASSERT_EQUAL(-1, pulseSegment(true, false, -3.0f, 50, 10));  // discharging
  TEST_ASSERT_EQUAL(-1, pulseSegment(true, true, 2.0f, 50, 10));    // stale
  TEST_ASSERT_EQUAL(-1, pulseSegment(false, false, 2.0f, 50, 10));  // no reading
}

void test_view_cycling() {
  TEST_ASSERT_EQUAL(1, viewCount(0));
  TEST_ASSERT_EQUAL(1, viewCount(1));
  TEST_ASSERT_EQUAL(3, viewCount(2));
  TEST_ASSERT_EQUAL(0, nextView(0, 1));
  TEST_ASSERT_EQUAL(1, nextView(0, 2));
  TEST_ASSERT_EQUAL(2, nextView(1, 2));
  TEST_ASSERT_EQUAL(0, nextView(2, 2));
  TEST_ASSERT_EQUAL(2, prevView(0, 2));
  TEST_ASSERT_EQUAL(0, prevView(1, 2));
  TEST_ASSERT_EQUAL(1, nextView(9, 2));  // out of range -> 0, then next
  TEST_ASSERT_EQUAL(4, prevView(0, 4));
  TEST_ASSERT_EQUAL(2, prevView(9, 2));  // out of range -> 0, then previous
  TEST_ASSERT_EQUAL(2, prevView(-1, 2));
}

void test_state_words() {
  AlertState none;
  AlertState low;
  low.active[static_cast<size_t>(AlertKind::SocLow)] = true;
  TEST_ASSERT_EQUAL_STRING("CHARGING", stateWord(Look::Charging, none).c_str());
  TEST_ASSERT_EQUAL_STRING("DISCHARGING", stateWord(Look::Discharging, none).c_str());
  TEST_ASSERT_EQUAL_STRING("IDLE", stateWord(Look::Idle, none).c_str());
  TEST_ASSERT_EQUAL_STRING("LOW", stateWord(Look::Alert, low).c_str());
  TEST_ASSERT_EQUAL_STRING("NO LINK", stateWord(Look::Stale, none).c_str());
  TEST_ASSERT_EQUAL_STRING("WAITING", stateWord(Look::Waiting, none).c_str());
}

void test_pill_texts() {
  AlertState none;
  const Estimate full{Estimate::Kind::Full, 185};
  const Estimate left{Estimate::Kind::Left, 370};
  const Estimate unknown{Estimate::Kind::Unknown, 0};
  TEST_ASSERT_EQUAL_STRING("CHARGING \xC2\xB7 FULL IN 3H 05M", pillText(Look::Charging, none, full, 0, true).c_str());
  TEST_ASSERT_EQUAL_STRING("CHARGING \xC2\xB7 FULL",
                           pillText(Look::Charging, none, Estimate{Estimate::Kind::Full, 0}, 0, true).c_str());
  TEST_ASSERT_EQUAL_STRING("DISCHARGING \xC2\xB7 LEFT 6H 10M", pillText(Look::Discharging, none, left, 0, true).c_str());
  TEST_ASSERT_EQUAL_STRING("DISCHARGING \xC2\xB7 LEFT >99H",
                           pillText(Look::Discharging, none, Estimate{Estimate::Kind::Left, 99 * 60 + 60}, 0, true).c_str());
  TEST_ASSERT_EQUAL_STRING("CHARGING", pillText(Look::Charging, none, unknown, 0, true).c_str());
  TEST_ASSERT_EQUAL_STRING("IDLE", pillText(Look::Idle, none, Estimate{Estimate::Kind::Idle, 0}, 0, true).c_str());
  TEST_ASSERT_EQUAL_STRING("NO LINK \xC2\xB7 12 MIN AGO", pillText(Look::Stale, none, unknown, 720, true).c_str());
  TEST_ASSERT_EQUAL_STRING("NO LINK \xC2\xB7 NO READING", pillText(Look::Stale, none, unknown, 0, false).c_str());
}

void test_pulse_level() {
  TEST_ASSERT_EQUAL(0, pulseLevel(0));
  TEST_ASSERT_EQUAL(255, pulseLevel(500));
  TEST_ASSERT_EQUAL(0, pulseLevel(1000));
  TEST_ASSERT_EQUAL(127, pulseLevel(250));
  TEST_ASSERT_EQUAL(127, pulseLevel(750));
  TEST_ASSERT_EQUAL(pulseLevel(125), pulseLevel(10125));
}

void test_should_animate() {
  TEST_ASSERT_TRUE(shouldAnimate(true, true, true, true, true, true));
  TEST_ASSERT_FALSE(shouldAnimate(false, true, true, true, true, true));  // HUD, Classic
  TEST_ASSERT_FALSE(shouldAnimate(true, false, true, true, true, true));  // on battery
  TEST_ASSERT_FALSE(shouldAnimate(true, true, false, true, true, true));  // dimmed
  TEST_ASSERT_FALSE(shouldAnimate(true, true, true, false, true, true));  // menu or cells page
  TEST_ASSERT_FALSE(shouldAnimate(true, true, true, true, false, true));  // nothing charging on screen
  TEST_ASSERT_FALSE(shouldAnimate(true, true, true, true, true, false));  // no sprite: pulsing on the display would flicker
}

void test_frame_pulse() {
  TEST_ASSERT_EQUAL(pulseLevel(250), framePulse(-1, true, false, 250));  // animating: the wave
  TEST_ASSERT_EQUAL(pulseLevel(500), framePulse(-1, true, false, 500));
  TEST_ASSERT_EQUAL(-1, framePulse(-1, false, false, 250));  // not animating: the resting level
  for (uint32_t ms = 0; ms < 1000; ms += 25) TEST_ASSERT_EQUAL(-1, framePulse(-1, true, true, ms));  // shot: frozen
  TEST_ASSERT_EQUAL(255, framePulse(255, true, true, 250));  // a demo pulse level wins, also for shot
  TEST_ASSERT_EQUAL(0, framePulse(0, false, false, 250));    // and when not animating
  TEST_ASSERT_EQUAL(96, framePulse(96, true, false, 500));
}

void test_pulse_only_frame() {
  const Shown v1{0, 1, false, ThemeId::Neon};  // Neon, battery view 1
  TEST_ASSERT_TRUE(pulseOnlyFrame(true, false, true, v1, v1, 1000, 1125));
  TEST_ASSERT_TRUE(pulseOnlyFrame(true, false, true, v1, v1, 1000, 1999));  // still the full frame's second
  TEST_ASSERT_FALSE(pulseOnlyFrame(false, false, true, v1, v1, 1000, 1125));  // not animating
  TEST_ASSERT_FALSE(pulseOnlyFrame(true, true, true, v1, v1, 1000, 1125));    // dirty: input, new data, a command
  TEST_ASSERT_FALSE(pulseOnlyFrame(true, false, false, v1, v1, 1000, 1125));  // the full frame recorded no cells
  TEST_ASSERT_FALSE(pulseOnlyFrame(true, false, true, v1, v1, 1000, 2000));   // a new second: clock, ages, blink
  TEST_ASSERT_FALSE(pulseOnlyFrame(true, false, true, v1, v1, 1875, 2000));
  TEST_ASSERT_FALSE(pulseOnlyFrame(true, false, true, v1, v1, 1000, 5125));
}

void test_pulse_only_needs_the_same_screen() {
  const Shown v1{0, 1, false, ThemeId::Neon};
  Shown s = v1;
  s.view = 0;  // the overview
  TEST_ASSERT_FALSE(pulseOnlyFrame(true, false, true, v1, s, 1000, 1125));
  s = v1;
  s.screen = 2;  // a menu
  TEST_ASSERT_FALSE(pulseOnlyFrame(true, false, true, v1, s, 1000, 1125));
  s = v1;
  s.cellsPage = true;
  TEST_ASSERT_FALSE(pulseOnlyFrame(true, false, true, v1, s, 1000, 1125));
  s = v1;
  s.theme = ThemeId::Hud;
  TEST_ASSERT_FALSE(pulseOnlyFrame(true, false, true, v1, s, 1000, 1125));
  TEST_ASSERT_FALSE(pulseOnlyFrame(true, false, true, Shown{}, v1, 1000, 1125));  // no full frame yet
}

void test_splash_remaining() {
  TEST_ASSERT_EQUAL_UINT32(2000, splashRemainingMs(1000, 1000, 2000));
  TEST_ASSERT_EQUAL_UINT32(500, splashRemainingMs(1000, 2500, 2000));
  TEST_ASSERT_EQUAL_UINT32(0, splashRemainingMs(1000, 3000, 2000));
  TEST_ASSERT_EQUAL_UINT32(0, splashRemainingMs(1000, 9000, 2000));
  TEST_ASSERT_EQUAL_UINT32(1000, splashRemainingMs(0xFFFFFF00u, 0xFFFFFF00u + 1000u, 2000));  // millis() wrap
}

void test_direction_mark() {
  TEST_ASSERT_EQUAL(static_cast<int>(Mark::Up), static_cast<int>(directionMark(true, false, 0.10f)));
  TEST_ASSERT_EQUAL(static_cast<int>(Mark::Up), static_cast<int>(directionMark(true, false, 4.2f)));
  TEST_ASSERT_EQUAL(static_cast<int>(Mark::Down), static_cast<int>(directionMark(true, false, -0.10f)));
  TEST_ASSERT_EQUAL(static_cast<int>(Mark::Down), static_cast<int>(directionMark(true, false, -6.8f)));
  TEST_ASSERT_EQUAL(static_cast<int>(Mark::None), static_cast<int>(directionMark(true, false, 0.05f)));
  TEST_ASSERT_EQUAL(static_cast<int>(Mark::None), static_cast<int>(directionMark(true, false, -0.05f)));
  TEST_ASSERT_EQUAL(static_cast<int>(Mark::None), static_cast<int>(directionMark(false, false, -6.8f)));
  TEST_ASSERT_EQUAL(static_cast<int>(Mark::None), static_cast<int>(directionMark(true, true, -6.8f)));
}

void test_blink_on() {
  TEST_ASSERT_TRUE(blinkOn(0));
  TEST_ASSERT_TRUE(blinkOn(999));
  TEST_ASSERT_FALSE(blinkOn(1000));
  TEST_ASSERT_FALSE(blinkOn(1999));
  TEST_ASSERT_TRUE(blinkOn(2000));
}

void test_second_changed() {
  TEST_ASSERT_FALSE(secondChanged(1000, 1999));
  TEST_ASSERT_TRUE(secondChanged(1999, 2000));
  TEST_ASSERT_TRUE(secondChanged(1500, 3200));
  TEST_ASSERT_FALSE(secondChanged(5000, 5000));
}

void test_shown_battery() {
  TEST_ASSERT_EQUAL(-1, shownBattery(0, 0));  // no batteries: the overview (the empty state)
  TEST_ASSERT_EQUAL(0, shownBattery(0, 1));   // one battery: the overview is its view
  TEST_ASSERT_EQUAL(-1, shownBattery(0, 2));  // the overview
  TEST_ASSERT_EQUAL(0, shownBattery(1, 2));
  TEST_ASSERT_EQUAL(1, shownBattery(2, 2));
  TEST_ASSERT_EQUAL(-1, shownBattery(0, 4));
  TEST_ASSERT_EQUAL(3, shownBattery(4, 4));
  TEST_ASSERT_EQUAL(-1, shownBattery(3, 2));   // out of range: drawn as the overview
  TEST_ASSERT_EQUAL(-1, shownBattery(-1, 3));
  TEST_ASSERT_EQUAL(-1, shownBattery(1, 0));
}

void test_mark_shown() {
  TEST_ASSERT_TRUE(markShown(Mark::Up, true));
  TEST_ASSERT_TRUE(markShown(Mark::Up, false));  // ▲ ignores the blink
  TEST_ASSERT_TRUE(markShown(Mark::Down, true));
  TEST_ASSERT_FALSE(markShown(Mark::Down, false));  // ▼ blinks
  TEST_ASSERT_FALSE(markShown(Mark::None, true));
  TEST_ASSERT_FALSE(markShown(Mark::None, false));
}

void test_readout() {
  BatteryReading x;
  x.voltage_v = 13.28f;
  x.current_a = 4.2f;
  x.power_w = -55.83f;
  x.temps_c = {25, 27, 26, 24, 20, 61};  // T1..T4, ambient, MOS
  Readout t = readout(x, true, TempUnit::C, false);
  TEST_ASSERT_EQUAL_STRING("13.28", t.volts.c_str());
  TEST_ASSERT_EQUAL_STRING("+4.20", t.amps.c_str());
  TEST_ASSERT_EQUAL_STRING("55.8", t.watts.c_str());  // unsigned
  TEST_ASSERT_EQUAL_STRING("27", t.temp.c_str());     // hottest of T1..T4
  TEST_ASSERT_EQUAL_STRING("81", readout(x, true, TempUnit::F, false).temp.c_str());
  TEST_ASSERT_EQUAL_STRING("61", readout(x, true, TempUnit::C, true).temp.c_str());  // TEMP alert: all six sensors
  x.current_a = -6.8f;
  TEST_ASSERT_EQUAL_STRING("-6.80", readout(x, true, TempUnit::C, false).amps.c_str());
  x.current_a = -0.004f;
  TEST_ASSERT_EQUAL_STRING("+0.00", readout(x, true, TempUnit::C, false).amps.c_str());  // no "-0.00"
  t = readout(x, false, TempUnit::C, false);
  TEST_ASSERT_EQUAL_STRING("--", t.volts.c_str());
  TEST_ASSERT_EQUAL_STRING("--", t.amps.c_str());
  TEST_ASSERT_EQUAL_STRING("--", t.watts.c_str());
  TEST_ASSERT_EQUAL_STRING("--", t.temp.c_str());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_flow_threshold);
  RUN_TEST(test_look_priority);
  RUN_TEST(test_look_labels);
  RUN_TEST(test_estimates);
  RUN_TEST(test_estimate_idle_and_unknown);
  RUN_TEST(test_full_while_charging);
  RUN_TEST(test_net_text);
  RUN_TEST(test_temperatures);
  RUN_TEST(test_shown_temperature);
  RUN_TEST(test_signal_bands);
  RUN_TEST(test_soc_level);
  RUN_TEST(test_device_battery_level);
  RUN_TEST(test_segments);
  RUN_TEST(test_view_cycling);
  RUN_TEST(test_state_words);
  RUN_TEST(test_pill_texts);
  RUN_TEST(test_pulse_segment);
  RUN_TEST(test_pulse_level);
  RUN_TEST(test_should_animate);
  RUN_TEST(test_frame_pulse);
  RUN_TEST(test_pulse_only_frame);
  RUN_TEST(test_pulse_only_needs_the_same_screen);
  RUN_TEST(test_splash_remaining);
  RUN_TEST(test_direction_mark);
  RUN_TEST(test_blink_on);
  RUN_TEST(test_second_changed);
  RUN_TEST(test_device_battery_text);
  RUN_TEST(test_shown_battery);
  RUN_TEST(test_mark_shown);
  RUN_TEST(test_readout);
  return UNITY_END();
}
