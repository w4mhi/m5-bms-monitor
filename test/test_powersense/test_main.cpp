#include <unity.h>
#include "PowerSense.h"

using namespace bms;

void setUp() {}
void tearDown() {}

void test_cell_level() {
  TEST_ASSERT_EQUAL(0, cellLevelPct(3000));
  TEST_ASSERT_EQUAL(0, cellLevelPct(3300));
  TEST_ASSERT_EQUAL(50, cellLevelPct(3700));
  TEST_ASSERT_EQUAL(76, cellLevelPct(3912));
  TEST_ASSERT_EQUAL(100, cellLevelPct(4100));
  TEST_ASSERT_EQUAL(100, cellLevelPct(4200));
}

void test_first_reading_decides_at_once() {
  UsbSense battery;
  TEST_ASSERT_FALSE(battery.step(-300, false));
  UsbSense usb;
  TEST_ASSERT_TRUE(usb.step(130, false));
}

void test_full_battery_at_rest_is_usb() {
  UsbSense s;
  TEST_ASSERT_TRUE(s.step(0, false));
  for (int i = 0; i < 10; i++) TEST_ASSERT_TRUE(s.step(-12, false));
}

void test_unplugging_takes_three_readings() {
  UsbSense s;
  s.step(130, false);
  TEST_ASSERT_TRUE(s.step(-300, false));
  TEST_ASSERT_TRUE(s.step(-300, false));
  TEST_ASSERT_FALSE(s.step(-300, false));
}

void test_load_peak_does_not_add_up() {
  UsbSense s;
  s.step(130, false);
  s.step(-300, false);
  s.step(-300, false);
  s.step(20, false);
  TEST_ASSERT_TRUE(s.step(-300, false));
  TEST_ASSERT_TRUE(s.step(-300, false));
}

void test_plugging_in_counts_at_once() {
  UsbSense s;
  s.step(-300, false);
  TEST_ASSERT_TRUE(s.step(130, false));
}

void test_computer_on_usb_wins() {
  UsbSense s;
  for (int i = 0; i < 5; i++) TEST_ASSERT_TRUE(s.step(-300, true));
}

void test_dim_delay() {
  TEST_ASSERT_EQUAL(120, dimDelayS(120, true));
  TEST_ASSERT_EQUAL(30, dimDelayS(120, false));
  TEST_ASSERT_EQUAL(10, dimDelayS(10, false));
  TEST_ASSERT_EQUAL(0, dimDelayS(0, true));
  TEST_ASSERT_EQUAL(0, dimDelayS(0, false));
  TEST_ASSERT_TRUE(kBatteryDimS < kBatterySleepS);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_cell_level);
  RUN_TEST(test_first_reading_decides_at_once);
  RUN_TEST(test_full_battery_at_rest_is_usb);
  RUN_TEST(test_unplugging_takes_three_readings);
  RUN_TEST(test_load_peak_does_not_add_up);
  RUN_TEST(test_plugging_in_counts_at_once);
  RUN_TEST(test_computer_on_usb_wins);
  RUN_TEST(test_dim_delay);
  return UNITY_END();
}
