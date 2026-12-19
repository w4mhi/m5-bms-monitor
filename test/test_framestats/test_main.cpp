#include <unity.h>
#include "core/FrameStats.h"

using bms::FrameStats;

void setUp() {}
void tearDown() {}

void test_empty_is_zero() {
  FrameStats s;
  TEST_ASSERT_EQUAL_UINT32(0, s.last());
  TEST_ASSERT_EQUAL_UINT32(0, s.max());
}

void test_last_and_max() {
  FrameStats s;
  s.add(40);
  TEST_ASSERT_EQUAL_UINT32(40, s.last());
  TEST_ASSERT_EQUAL_UINT32(40, s.max());
  s.add(90);
  s.add(25);
  TEST_ASSERT_EQUAL_UINT32(25, s.last());
  TEST_ASSERT_EQUAL_UINT32(90, s.max());
}

void test_max_covers_only_the_last_16() {
  FrameStats s;
  s.add(500);  // falls out after 16 more frames
  for (int i = 0; i < 15; i++) s.add(10);
  TEST_ASSERT_EQUAL_UINT32(500, s.max());  // still the 16th newest
  s.add(10);
  TEST_ASSERT_EQUAL_UINT32(10, s.max());
  TEST_ASSERT_EQUAL_UINT32(10, s.last());
}

void test_sixteen_distinct_values() {
  FrameStats s;
  for (uint32_t i = 1; i <= 20; i++) s.add(i);
  TEST_ASSERT_EQUAL_UINT32(20, s.last());
  TEST_ASSERT_EQUAL_UINT32(20, s.max());
  for (int i = 0; i < 15; i++) s.add(1);
  TEST_ASSERT_EQUAL_UINT32(20, s.max());  // 20 is the 16th newest
  s.add(1);
  TEST_ASSERT_EQUAL_UINT32(1, s.max());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_empty_is_zero);
  RUN_TEST(test_last_and_max);
  RUN_TEST(test_max_covers_only_the_last_16);
  RUN_TEST(test_sixteen_distinct_values);
  return UNITY_END();
}
