#include <unity.h>
#include <algorithm>
#include <string>
#include "../fixtures/frames.h"
#include "core/CsvFormat.h"
#include "core/EcoWorthyProtocol.h"
#include "core/TextFormat.h"

using namespace bms;

void setUp() {}
void tearDown() {}

static BatteryReading fixtureReading() {
  BatteryReading r;
  proto::Frame f;
  auto info = fixtures::hex(fixtures::kInfo1A2B);
  proto::parseFrame(info.data(), info.size(), f);
  proto::decodeInfo(f.payload, r);
  auto cells = fixtures::hex(fixtures::kCells1A2B);
  proto::parseFrame(cells.data(), cells.size(), f);
  proto::decodeCells(f.payload, r);
  return r;
}

static std::tm sampleTime() {
  std::tm t{};
  t.tm_year = 126;  // 2026
  t.tm_mon = 11;    // December
  t.tm_mday = 17;
  t.tm_hour = 17;
  t.tm_min = 5;
  return t;
}

static int countChar(const std::string& s, char c) { return static_cast<int>(std::count(s.begin(), s.end(), c)); }

void test_header_has_38_columns() {
  const std::string h = csv::header();
  TEST_ASSERT_EQUAL(37, countChar(h, ','));
  TEST_ASSERT_EQUAL('\n', h.back());
  TEST_ASSERT_EQUAL(0, h.rfind("time,battery,mac,status,voltage_v", 0));
  TEST_ASSERT_TRUE(h.find(",cell16_v\n") != std::string::npos);
}

void test_iso_time_with_offsets() {
  TEST_ASSERT_EQUAL_STRING("2026-12-17T17:05:00-08:00", csv::isoTime(sampleTime(), -480).c_str());
  TEST_ASSERT_EQUAL_STRING("2026-12-17T17:05:00+05:30", csv::isoTime(sampleTime(), 330).c_str());
  TEST_ASSERT_EQUAL_STRING("2026-12-17T17:05:00+00:00", csv::isoTime(sampleTime(), 0).c_str());
}

void test_daily_file_name() {
  TEST_ASSERT_EQUAL_STRING("2026-12-17.csv", csv::dailyFileName(sampleTime()).c_str());
}

void test_row_for_fixture() {
  BatteryReading r = fixtureReading();
  const std::string row = csv::row("2026-12-17T17:05:00-08:00", "ECO1A2B", "aa:bb:cc:dd:ee:ff", "ok", &r);
  TEST_ASSERT_EQUAL_STRING(
      "2026-12-17T17:05:00-08:00,ECO1A2B,aa:bb:cc:dd:ee:ff,ok,13.350,0.000,0.00,99,100,19.89,20.00,0,"
      "21,26,26,26,22,26,4,3.331,3.345,14,3.332,3.345,3.343,3.331,,,,,,,,,,,,\n",
      row.c_str());
}

void test_error_row_has_empty_values() {
  const std::string row = csv::row("t", "ECO3C4D", "m", "timeout", nullptr);
  TEST_ASSERT_EQUAL(37, countChar(row, ','));
  TEST_ASSERT_EQUAL(0, row.rfind("t,ECO3C4D,m,timeout,,", 0));
}

void test_names_with_commas_are_quoted() {
  const std::string row = csv::row("t", "Van, rear", "m", "timeout", nullptr);
  TEST_ASSERT_EQUAL(0, row.rfind("t,\"Van, rear\",m,", 0));
}

void test_age_text() {
  TEST_ASSERT_EQUAL_STRING("just now", ageText(5).c_str());
  TEST_ASSERT_EQUAL_STRING("45 s ago", ageText(45).c_str());
  TEST_ASSERT_EQUAL_STRING("3 min ago", ageText(200).c_str());
  TEST_ASSERT_EQUAL_STRING("2 h ago", ageText(7300).c_str());
}

// A monospace fake: 8 px per byte, so a cut in the middle of a character would measure narrower.
static int byteWidth(const std::string& s) { return static_cast<int>(s.size()) * 8; }

void test_utf8_len() {
  TEST_ASSERT_EQUAL(1, utf8Len("A"));
  TEST_ASSERT_EQUAL(2, utf8Len("\xC2\xB0" "C"));          // degree sign
  TEST_ASSERT_EQUAL(3, utf8Len("\xE2\x96\xB2"));          // up triangle
  TEST_ASSERT_EQUAL(4, utf8Len("\xF0\x9F\x94\x8B"));      // a 4-byte emoji
  TEST_ASSERT_EQUAL(1, utf8Len("\x80" "A"));              // a stray continuation byte
  TEST_ASSERT_EQUAL(1, utf8Len("\xC3" "A"));              // a lead byte without its continuation
  TEST_ASSERT_EQUAL(4, utf8Len("\xC3\x80\x80\x80\x80"));  // at most 4 bytes
}

void test_utf8_prev() {
  const std::string s = "a\xC2\xB0" "b\xE2\x96\xB2\xF0\x9F\x94\x8B";  // a ° b ▲ emoji: bytes 0, 1-2, 3, 4-6, 7-10
  TEST_ASSERT_EQUAL(7, utf8Prev(s, 11));
  TEST_ASSERT_EQUAL(4, utf8Prev(s, 7));
  TEST_ASSERT_EQUAL(3, utf8Prev(s, 4));
  TEST_ASSERT_EQUAL(1, utf8Prev(s, 3));
  TEST_ASSERT_EQUAL(0, utf8Prev(s, 1));
  TEST_ASSERT_EQUAL(0, utf8Prev(s, 0));
  TEST_ASSERT_EQUAL(1, utf8Prev(std::string("a\x80"), 2));   // a stray continuation byte is one character
  TEST_ASSERT_EQUAL(1, utf8Prev(std::string("a\xC3"), 2));   // so is a lone lead byte
  // Stepping back agrees with utf8Len stepping forward: C3 80 80 80 | 80 | 80.
  const std::string run = "\xC3\x80\x80\x80\x80\x80";
  TEST_ASSERT_EQUAL(5, utf8Prev(run, 6));
  TEST_ASSERT_EQUAL(4, utf8Prev(run, 5));
  TEST_ASSERT_EQUAL(0, utf8Prev(run, 4));
}

void test_fit_text() {
  TEST_ASSERT_EQUAL_STRING("ECO1A2B", fitText("ECO1A2B", 56, byteWidth).c_str());  // fits as is
  TEST_ASSERT_EQUAL_STRING("ECO1..", fitText("ECO1A2B", 55, byteWidth).c_str());   // cut until the ".." fits
  TEST_ASSERT_EQUAL_STRING("E..", fitText("ECO1A2B", 0, byteWidth).c_str());       // one character is kept
  TEST_ASSERT_EQUAL_STRING("", fitText("", 0, byteWidth).c_str());
  // Whole characters only: popping bytes would stop at "a\xC2.." (32 px), half a degree sign.
  TEST_ASSERT_EQUAL_STRING("a..", fitText("a\xC2\xB0\xC2\xB0", 39, byteWidth).c_str());
  TEST_ASSERT_EQUAL_STRING("a\xC2\xB0..", fitText("a\xC2\xB0\xC2\xB0\xC2\xB0", 40, byteWidth).c_str());
  TEST_ASSERT_EQUAL_STRING("\xC2\xB0..", fitText("\xC2\xB0\xC2\xB0", 0, byteWidth).c_str());  // bytes: "\xC2.."
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_header_has_38_columns);
  RUN_TEST(test_iso_time_with_offsets);
  RUN_TEST(test_daily_file_name);
  RUN_TEST(test_row_for_fixture);
  RUN_TEST(test_error_row_has_empty_values);
  RUN_TEST(test_names_with_commas_are_quoted);
  RUN_TEST(test_age_text);
  RUN_TEST(test_utf8_len);
  RUN_TEST(test_utf8_prev);
  RUN_TEST(test_fit_text);
  return UNITY_END();
}
