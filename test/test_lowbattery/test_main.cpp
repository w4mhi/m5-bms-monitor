#include <unity.h>
#include "core/LowBattery.h"

using namespace bms;

void setUp() {}
void tearDown() {}

void test_usb_resets() {
  LowBattery lb;
  lb.setCount(2);
  TEST_ASSERT_FALSE(lb.step(true, 5, 0));
  TEST_ASSERT_EQUAL(0, lb.count());
}

void test_pct_at_threshold_resets() {
  LowBattery lb;
  lb.setCount(2);
  TEST_ASSERT_FALSE(lb.step(false, 10, 0));
  TEST_ASSERT_EQUAL(0, lb.count());
  lb.setCount(2);
  lb.step(false, 100, 0);
  TEST_ASSERT_EQUAL(0, lb.count());
}

void test_failed_read_ignored() {
  LowBattery lb;
  lb.setCount(2);
  TEST_ASSERT_FALSE(lb.step(false, -1, 0));
  TEST_ASSERT_EQUAL(2, lb.count());
}

void test_first_low_reading_counts_at_once() {
  LowBattery lb;
  TEST_ASSERT_FALSE(lb.step(false, 9, 0));
  TEST_ASSERT_EQUAL(1, lb.count());
}

void test_second_within_gap_does_not_count() {
  LowBattery lb;
  lb.step(false, 9, 1000);
  lb.step(false, 9, 10999);
  TEST_ASSERT_EQUAL(1, lb.count());
}

void test_after_gap_counts() {
  LowBattery lb;
  lb.step(false, 9, 1000);
  lb.step(false, 9, 11000);
  TEST_ASSERT_EQUAL(2, lb.count());
}

void test_carried_count_continues() {
  LowBattery lb;
  lb.setCount(2);
  TEST_ASSERT_TRUE(lb.step(false, 3, 500));  // first reading of this boot counts at once
  TEST_ASSERT_EQUAL(3, lb.count());
}

void test_third_count_powers_off() {
  LowBattery lb;
  TEST_ASSERT_FALSE(lb.step(false, 5, 0));
  TEST_ASSERT_FALSE(lb.step(false, 5, 10000));
  TEST_ASSERT_TRUE(lb.step(false, 5, 20000));
}

void test_recovery_resets_count() {
  LowBattery lb;
  lb.step(false, 5, 0);
  lb.step(false, 5, 10000);
  lb.step(false, 50, 20000);
  TEST_ASSERT_EQUAL(0, lb.count());
  TEST_ASSERT_FALSE(lb.step(false, 5, 30000));
}

void test_set_count_clamps() {
  LowBattery lb;
  lb.setCount(99);
  TEST_ASSERT_EQUAL(LowBattery::kReadingsToPowerOff, lb.count());
  lb.setCount(-4);
  TEST_ASSERT_EQUAL(0, lb.count());
}

void test_reset_clears_count_and_boot_flag() {
  LowBattery lb;
  lb.step(false, 5, 0);
  lb.reset();
  TEST_ASSERT_EQUAL(0, lb.count());
  lb.step(false, 5, 1);  // counts at once again
  TEST_ASSERT_EQUAL(1, lb.count());
}

void test_millis_wrap() {
  LowBattery lb;
  lb.step(false, 5, 0xFFFFFFF0u);
  lb.step(false, 5, 5);  // 21 ms later across the wrap
  TEST_ASSERT_EQUAL(1, lb.count());
  lb.step(false, 5, 0xFFFFFFF0u + 10000u);
  TEST_ASSERT_EQUAL(2, lb.count());
}

void test_usb_keeps_first_low_flag() {
  LowBattery lb;
  lb.step(false, 5, 0);
  lb.step(true, 5, 1);
  lb.step(false, 5, 2);
  TEST_ASSERT_EQUAL(0, lb.count());  // USB clears the count but keeps the first-low flag: a low within 10 s does not count
}

void test_failed_read_keeps_gap_timer() {
  LowBattery lb;
  lb.step(false, 5, 0);
  lb.step(false, -1, 9000);
  lb.step(false, 5, 10000);
  TEST_ASSERT_EQUAL(2, lb.count());
}

void test_carried_count_non_first_reading() {
  LowBattery lb;
  lb.setCount(1);
  lb.step(false, 5, 0);
  lb.step(false, 5, 5000);
  TEST_ASSERT_EQUAL(2, lb.count());
}

void test_stays_powered_off() {
  LowBattery lb;
  lb.setCount(2);
  TEST_ASSERT_TRUE(lb.step(false, 5, 0));
  TEST_ASSERT_TRUE(lb.step(false, 5, 100));
  TEST_ASSERT_EQUAL(3, lb.count());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_usb_resets);
  RUN_TEST(test_pct_at_threshold_resets);
  RUN_TEST(test_failed_read_ignored);
  RUN_TEST(test_first_low_reading_counts_at_once);
  RUN_TEST(test_second_within_gap_does_not_count);
  RUN_TEST(test_after_gap_counts);
  RUN_TEST(test_carried_count_continues);
  RUN_TEST(test_third_count_powers_off);
  RUN_TEST(test_recovery_resets_count);
  RUN_TEST(test_set_count_clamps);
  RUN_TEST(test_reset_clears_count_and_boot_flag);
  RUN_TEST(test_millis_wrap);
  RUN_TEST(test_usb_keeps_first_low_flag);
  RUN_TEST(test_failed_read_keeps_gap_timer);
  RUN_TEST(test_carried_count_non_first_reading);
  RUN_TEST(test_stays_powered_off);
  return UNITY_END();
}
