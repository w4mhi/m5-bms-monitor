#include <unity.h>
#include "TapSense.h"

using namespace bms;

void setUp() {}
void tearDown() {}

static void settle(TapSense& t) {
  for (int i = 0; i < TapSense::kSettleSamples; i++) TEST_ASSERT_FALSE(t.feed(0, 0, 1000));
}

void test_rest_with_noise_is_no_tap() {
  TapSense t;
  settle(t);
  for (int i = 0; i < 1000; i++) TEST_ASSERT_FALSE(t.feed(i % 2 ? 6 : -6, 0, 1000));
  TEST_ASSERT_TRUE(t.peakMg() < 15);
}

void test_tap_on_any_axis() {
  for (int axis = 0; axis < 3; axis++) {
    TapSense t;
    settle(t);
    TEST_ASSERT_TRUE(t.feed(axis == 0 ? 80 : 0, axis == 1 ? -80 : 0, axis == 2 ? 1080 : 1000));
    TEST_ASSERT_EQUAL(80, t.peakMg());
  }
}

void test_movement_while_settling_is_ignored() {
  TapSense t;
  TEST_ASSERT_FALSE(t.feed(0, 0, 1000));
  TEST_ASSERT_FALSE(t.feed(500, 0, 1000));
  TEST_ASSERT_EQUAL(0, t.peakMg());
}

void test_slow_tilt_is_no_tap() {
  TapSense t;
  settle(t);
  for (int i = 0; i < 500; i++) TEST_ASSERT_FALSE(t.feed(i, 0, 1000));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_rest_with_noise_is_no_tap);
  RUN_TEST(test_tap_on_any_axis);
  RUN_TEST(test_movement_while_settling_is_ignored);
  RUN_TEST(test_slow_tilt_is_no_tap);
  return UNITY_END();
}
