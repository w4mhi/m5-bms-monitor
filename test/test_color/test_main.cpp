#include <unity.h>
#include "core/Color565.h"

using namespace bms;

void setUp() {}
void tearDown() {}

void test_blend_ends_and_middle() {
  TEST_ASSERT_EQUAL_HEX16(0xF95A, blend565(0xF95A, 0x0822, 0));
  TEST_ASSERT_EQUAL_HEX16(0x0822, blend565(0xF95A, 0x0822, 255));
  TEST_ASSERT_EQUAL_HEX16(0x8410, blend565(0x0000, 0xFFFF, 128));  // rounded: 16/31, 32/63, 16/31
  TEST_ASSERT_EQUAL_HEX16(0x0000, blend565(0x0000, 0xFFFF, -5));   // clamped
  TEST_ASSERT_EQUAL_HEX16(0xFFFF, blend565(0x0000, 0xFFFF, 300));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_blend_ends_and_middle);
  return UNITY_END();
}
