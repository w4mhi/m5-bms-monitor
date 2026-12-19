#include <unity.h>
#include "core/ConfigSource.h"

using namespace bms;

void setUp() {}
void tearDown() {}

static const char* kGood = "[app]\ninterval_min = 5\n";

void test_usable_text() {
  TEST_ASSERT_FALSE(configTextUsable(""));
  TEST_ASSERT_FALSE(configTextUsable("   \n"));
  TEST_ASSERT_FALSE(configTextUsable("garbage"));
  TEST_ASSERT_TRUE(configTextUsable(kGood));
}

void test_no_card_uses_nvs_or_defaults() {
  BootDecision d = decideBoot(false, false, false, "", true, false);
  TEST_ASSERT_TRUE(d.source == ConfigSource::Nvs);
  TEST_ASSERT_FALSE(d.writeSd || d.backupSd || d.writeNvs);
  d = decideBoot(false, false, false, "", false, true);
  TEST_ASSERT_TRUE(d.source == ConfigSource::Defaults);
  TEST_ASSERT_FALSE(d.writeSd || d.backupSd || d.writeNvs);
}

void test_dirty_nvs_wins_and_keeps_backup() {
  BootDecision d = decideBoot(true, true, true, kGood, true, true);
  TEST_ASSERT_TRUE(d.source == ConfigSource::Nvs);
  TEST_ASSERT_TRUE(d.writeSd);
  TEST_ASSERT_TRUE(d.backupSd);
  TEST_ASSERT_FALSE(d.writeNvs);
  d = decideBoot(true, false, false, "", true, true);
  TEST_ASSERT_TRUE(d.writeSd);
  TEST_ASSERT_FALSE(d.backupSd);
}

void test_usable_file_wins_when_clean() {
  BootDecision d = decideBoot(true, true, true, kGood, true, false);
  TEST_ASSERT_TRUE(d.source == ConfigSource::Sd);
  TEST_ASSERT_FALSE(d.writeSd || d.backupSd);
  TEST_ASSERT_TRUE(d.writeNvs);
}

void test_unusable_file_is_backed_up() {
  BootDecision d = decideBoot(true, true, true, "", true, false);
  TEST_ASSERT_TRUE(d.source == ConfigSource::Nvs);
  TEST_ASSERT_TRUE(d.writeSd && d.backupSd);
  TEST_ASSERT_FALSE(d.writeNvs);
  d = decideBoot(true, true, false, "", false, false);  // read failed, no NVS
  TEST_ASSERT_TRUE(d.source == ConfigSource::Defaults);
  TEST_ASSERT_TRUE(d.writeSd && d.backupSd);
  d = decideBoot(true, true, true, "garbage", true, false);
  TEST_ASSERT_TRUE(d.backupSd);
}

void test_no_file_creates_one() {
  BootDecision d = decideBoot(true, false, false, "", true, false);
  TEST_ASSERT_TRUE(d.source == ConfigSource::Nvs);
  TEST_ASSERT_TRUE(d.writeSd);
  TEST_ASSERT_FALSE(d.backupSd);
  d = decideBoot(true, false, false, "", false, false);
  TEST_ASSERT_TRUE(d.source == ConfigSource::Defaults);
  TEST_ASSERT_TRUE(d.writeSd);
}

void test_dirty_without_nvs_is_treated_clean() {
  BootDecision d = decideBoot(true, true, true, kGood, false, true);
  TEST_ASSERT_TRUE(d.source == ConfigSource::Sd);
  TEST_ASSERT_FALSE(d.writeSd);
}

void test_no_card_dirty_changes_nothing() {
  BootDecision d = decideBoot(false, false, false, "", true, true);
  TEST_ASSERT_TRUE(d.source == ConfigSource::Nvs);
  TEST_ASSERT_FALSE(d.writeSd || d.backupSd || d.writeNvs);
}

void test_read_failure_with_nvs_backs_up() {
  BootDecision d = decideBoot(true, true, false, "", true, false);
  TEST_ASSERT_TRUE(d.source == ConfigSource::Nvs);
  TEST_ASSERT_TRUE(d.writeSd && d.backupSd);
  TEST_ASSERT_FALSE(d.writeNvs);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_usable_text);
  RUN_TEST(test_no_card_uses_nvs_or_defaults);
  RUN_TEST(test_dirty_nvs_wins_and_keeps_backup);
  RUN_TEST(test_usable_file_wins_when_clean);
  RUN_TEST(test_unusable_file_is_backed_up);
  RUN_TEST(test_no_file_creates_one);
  RUN_TEST(test_dirty_without_nvs_is_treated_clean);
  RUN_TEST(test_no_card_dirty_changes_nothing);
  RUN_TEST(test_read_failure_with_nvs_backs_up);
  return UNITY_END();
}
