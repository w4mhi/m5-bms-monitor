#include <unity.h>
#include "core/AlertEngine.h"

using namespace bms;

void setUp() {}
void tearDown() {}

static BatteryReading reading(int soc, std::vector<uint16_t> cells, int8_t temp = 25) {
  BatteryReading r;
  r.soc_pct = static_cast<uint8_t>(soc);
  r.cell_count = static_cast<uint8_t>(cells.size());
  for (size_t i = 0; i < cells.size(); i++) r.cells_mv[i] = cells[i];
  r.temps_c.fill(temp);
  return r;
}

static const std::vector<uint16_t> kHealthy = {3330, 3340, 3335, 3332};

void test_healthy_reading_raises_nothing() {
  AlertState st;
  AlertLimits lim;
  auto r = reading(80, kHealthy);
  TEST_ASSERT_EQUAL(0, evaluateAlerts(st, lim, &r).size());
  TEST_ASSERT_FALSE(st.any());
}

void test_soc_low_fires_once_and_clears_with_margin() {
  AlertState st;
  AlertLimits lim;
  auto low = reading(19, kHealthy);
  auto fired = evaluateAlerts(st, lim, &low);
  TEST_ASSERT_EQUAL(1, fired.size());
  TEST_ASSERT_EQUAL(static_cast<int>(AlertKind::SocLow), static_cast<int>(fired[0]));
  TEST_ASSERT_EQUAL(0, evaluateAlerts(st, lim, &low).size());  // no repeat
  auto edge = reading(21, kHealthy);
  evaluateAlerts(st, lim, &edge);
  TEST_ASSERT_TRUE(st.isActive(AlertKind::SocLow));  // inside the margin
  auto ok = reading(22, kHealthy);
  evaluateAlerts(st, lim, &ok);
  TEST_ASSERT_FALSE(st.isActive(AlertKind::SocLow));
  TEST_ASSERT_EQUAL(1, evaluateAlerts(st, lim, &low).size());  // fires again
}

void test_cell_low_and_high() {
  AlertState st;
  AlertLimits lim;
  auto low = reading(50, {2990, 3300, 3300, 3300});
  evaluateAlerts(st, lim, &low);
  TEST_ASSERT_TRUE(st.isActive(AlertKind::CellLow));
  auto near = reading(50, {3010, 3020, 3020, 3020});
  evaluateAlerts(st, lim, &near);
  TEST_ASSERT_TRUE(st.isActive(AlertKind::CellLow));
  auto back = reading(50, {3020, 3030, 3030, 3030});
  evaluateAlerts(st, lim, &back);
  TEST_ASSERT_FALSE(st.isActive(AlertKind::CellLow));

  auto high = reading(100, {3660, 3600, 3600, 3600});
  evaluateAlerts(st, lim, &high);
  TEST_ASSERT_TRUE(st.isActive(AlertKind::CellHigh));
  auto high2 = reading(100, {3640, 3600, 3600, 3600});
  evaluateAlerts(st, lim, &high2);
  TEST_ASSERT_TRUE(st.isActive(AlertKind::CellHigh));
  auto okHigh = reading(100, {3630, 3600, 3600, 3600});
  evaluateAlerts(st, lim, &okHigh);
  TEST_ASSERT_FALSE(st.isActive(AlertKind::CellHigh));
}

void test_spread_and_temperature() {
  AlertState st;
  AlertLimits lim;
  auto wide = reading(50, {3300, 3401, 3350, 3350});  // 101 mV
  evaluateAlerts(st, lim, &wide);
  TEST_ASSERT_TRUE(st.isActive(AlertKind::CellSpread));
  auto mid = reading(50, {3300, 3385, 3350, 3350});  // 85 mV: inside the margin
  evaluateAlerts(st, lim, &mid);
  TEST_ASSERT_TRUE(st.isActive(AlertKind::CellSpread));
  auto tight = reading(50, {3300, 3380, 3350, 3350});  // 80 mV: clears
  evaluateAlerts(st, lim, &tight);
  TEST_ASSERT_FALSE(st.isActive(AlertKind::CellSpread));

  auto hot = reading(50, kHealthy, 51);
  evaluateAlerts(st, lim, &hot);
  TEST_ASSERT_TRUE(st.isActive(AlertKind::TempHigh));
  auto warm = reading(50, kHealthy, 49);
  evaluateAlerts(st, lim, &warm);
  TEST_ASSERT_TRUE(st.isActive(AlertKind::TempHigh));
  auto cool = reading(50, kHealthy, 48);
  evaluateAlerts(st, lim, &cool);
  TEST_ASSERT_FALSE(st.isActive(AlertKind::TempHigh));
}

void test_no_reply_after_missed_polls() {
  AlertState st;
  AlertLimits lim;  // missed_polls = 2
  TEST_ASSERT_EQUAL(0, evaluateAlerts(st, lim, nullptr).size());
  auto fired = evaluateAlerts(st, lim, nullptr);
  TEST_ASSERT_EQUAL(1, fired.size());
  TEST_ASSERT_EQUAL(static_cast<int>(AlertKind::NoReply), static_cast<int>(fired[0]));
  TEST_ASSERT_EQUAL(0, evaluateAlerts(st, lim, nullptr).size());
  auto r = reading(80, kHealthy);
  evaluateAlerts(st, lim, &r);
  TEST_ASSERT_FALSE(st.isActive(AlertKind::NoReply));
  TEST_ASSERT_EQUAL_UINT8(0, st.missed);
}

void test_first_active_and_labels() {
  AlertState st;
  TEST_ASSERT_EQUAL(static_cast<int>(AlertKind::Count), static_cast<int>(st.firstActive()));
  st.active[static_cast<size_t>(AlertKind::TempHigh)] = true;
  TEST_ASSERT_EQUAL(static_cast<int>(AlertKind::TempHigh), static_cast<int>(st.firstActive()));
  TEST_ASSERT_EQUAL_STRING("Too hot", alertLabel(AlertKind::TempHigh));
  TEST_ASSERT_EQUAL_STRING("No reply", alertLabel(AlertKind::NoReply));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_healthy_reading_raises_nothing);
  RUN_TEST(test_soc_low_fires_once_and_clears_with_margin);
  RUN_TEST(test_cell_low_and_high);
  RUN_TEST(test_spread_and_temperature);
  RUN_TEST(test_no_reply_after_missed_polls);
  RUN_TEST(test_first_active_and_labels);
  return UNITY_END();
}
