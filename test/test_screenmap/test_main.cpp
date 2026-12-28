#include <unity.h>
#include "core/ScreenMap.h"

using bms::ScreenMap;

void setUp() {}
void tearDown() {}

void test_core2_is_one_to_one() {
  const ScreenMap m;
  TEST_ASSERT_TRUE(m.contains(0, 0));
  TEST_ASSERT_TRUE(m.contains(319, 239));
  TEST_ASSERT_FALSE(m.contains(100, 240));  // the Core2's button area below the screen
  TEST_ASSERT_EQUAL_INT(123, m.toPictureX(123));
  TEST_ASSERT_EQUAL_INT(45, m.toPictureY(45));
}

void test_tab5_maps_corners() {
  const ScreenMap m{320, 0, 3};
  TEST_ASSERT_FALSE(m.contains(319, 10));  // the button strip
  TEST_ASSERT_TRUE(m.contains(320, 0));
  TEST_ASSERT_TRUE(m.contains(1279, 719));
  TEST_ASSERT_FALSE(m.contains(1280, 719));
  TEST_ASSERT_EQUAL_INT(0, m.toPictureX(320));
  TEST_ASSERT_EQUAL_INT(0, m.toPictureX(322));
  TEST_ASSERT_EQUAL_INT(1, m.toPictureX(323));
  TEST_ASSERT_EQUAL_INT(319, m.toPictureX(1279));
  TEST_ASSERT_EQUAL_INT(239, m.toPictureY(719));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_core2_is_one_to_one);
  RUN_TEST(test_tab5_maps_corners);
  return UNITY_END();
}
