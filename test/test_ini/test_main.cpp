#include <unity.h>
#include "core/Ini.h"

using bms::Ini;

void setUp() {}
void tearDown() {}

void test_parses_sections_and_keys() {
  Ini ini = Ini::parse("[general]\ninterval_min = 5\n\n[mqtt]\nhost=192.168.1.10\n");
  TEST_ASSERT_EQUAL_STRING("5", ini.get("general", "interval_min").c_str());
  TEST_ASSERT_EQUAL_STRING("192.168.1.10", ini.get("mqtt", "host").c_str());
}

void test_missing_key_returns_default() {
  Ini ini = Ini::parse("[general]\n");
  TEST_ASSERT_EQUAL_STRING("x", ini.get("general", "nope", "x").c_str());
  TEST_ASSERT_EQUAL_STRING("", ini.get("other", "nope").c_str());
  TEST_ASSERT_FALSE(ini.has("general", "nope"));
  TEST_ASSERT_TRUE(ini.hasSection("general"));
}

void test_skips_comments_and_strips_inline_comments() {
  Ini ini = Ini::parse("; top\n# hash\n[general]\ntimezone = PST8PDT,M3.2.0,M11.1.0   ; POSIX TZ\n");
  TEST_ASSERT_EQUAL_STRING("PST8PDT,M3.2.0,M11.1.0", ini.get("general", "timezone").c_str());
}

void test_semicolon_inside_value_without_space_is_kept() {
  Ini ini = Ini::parse("[wifi]\npass1 = ab;cd#ef\n");
  TEST_ASSERT_EQUAL_STRING("ab;cd#ef", ini.get("wifi", "pass1").c_str());
}

void test_quoted_values_keep_spaces_and_semicolons() {
  Ini ini = Ini::parse("[wifi]\npass1 = \" a ; b \"\n");
  TEST_ASSERT_EQUAL_STRING(" a ; b ", ini.get("wifi", "pass1").c_str());
}

void test_value_may_contain_equals() {
  Ini ini = Ini::parse("[wifi]\npass1 = a=b=c\n");
  TEST_ASSERT_EQUAL_STRING("a=b=c", ini.get("wifi", "pass1").c_str());
}

void test_lookup_ignores_case() {
  Ini ini = Ini::parse("[General]\nInterval_Min = 7\n");
  TEST_ASSERT_EQUAL_STRING("7", ini.get("general", "interval_min").c_str());
}

void test_set_updates_and_appends() {
  Ini ini = Ini::parse("[general]\na = 1\n");
  ini.set("general", "a", "2");
  ini.set("general", "b", "3");
  ini.set("new", "c", "4");
  TEST_ASSERT_EQUAL_STRING("2", ini.get("general", "a").c_str());
  TEST_ASSERT_EQUAL_STRING("3", ini.get("general", "b").c_str());
  TEST_ASSERT_EQUAL_STRING("4", ini.get("new", "c").c_str());
}

void test_remove_key_and_section() {
  Ini ini = Ini::parse("[a]\nx = 1\ny = 2\n[b]\nz = 3\n");
  ini.removeKey("a", "x");
  ini.removeSection("b");
  TEST_ASSERT_FALSE(ini.has("a", "x"));
  TEST_ASSERT_TRUE(ini.has("a", "y"));
  TEST_ASSERT_FALSE(ini.hasSection("b"));
}

void test_round_trip_keeps_unknown_keys() {
  Ini ini = Ini::parse("[general]\ninterval_min = 5\ncustom = keep me\n[extra]\nfoo = bar\n");
  ini.set("general", "interval_min", "10");
  Ini again = Ini::parse(ini.serialize());
  TEST_ASSERT_EQUAL_STRING("10", again.get("general", "interval_min").c_str());
  TEST_ASSERT_EQUAL_STRING("keep me", again.get("general", "custom").c_str());
  TEST_ASSERT_EQUAL_STRING("bar", again.get("extra", "foo").c_str());
}

void test_serialize_quotes_values_that_need_it() {
  Ini ini;
  ini.set("wifi", "pass1", " x ; y");
  Ini again = Ini::parse(ini.serialize());
  TEST_ASSERT_EQUAL_STRING(" x ; y", again.get("wifi", "pass1").c_str());
}

void test_serialize_layout() {
  Ini ini;
  ini.set("general", "interval_min", "5");
  ini.set("mqtt", "host", "");
  const std::string expected =
      "; BMS Monitor settings. The device rewrites this file and does not keep comments.\n"
      "\n[general]\ninterval_min = 5\n"
      "\n[mqtt]\nhost = \n";
  TEST_ASSERT_EQUAL_STRING(expected.c_str(), ini.serialize().c_str());
}

void test_keys_before_first_section() {
  Ini ini = Ini::parse("top = 1\n[a]\nx = 2\n");
  TEST_ASSERT_EQUAL_STRING("1", ini.get("", "top").c_str());
  Ini again = Ini::parse(ini.serialize());
  TEST_ASSERT_EQUAL_STRING("1", again.get("", "top").c_str());
  TEST_ASSERT_EQUAL_STRING("2", again.get("a", "x").c_str());
}

void test_bom_is_ignored() {
  Ini ini = Ini::parse("\xEF\xBB\xBF[general]\ninterval_min = 5\n");
  TEST_ASSERT_EQUAL_STRING("5", ini.get("general", "interval_min").c_str());
  TEST_ASSERT_FALSE(ini.has("", "interval_min"));
}

void test_crlf_line_endings() {
  Ini ini = Ini::parse("[wifi]\r\nssid1 = Home\r\npass1 = pw\r\n");
  TEST_ASSERT_EQUAL_STRING("pw", ini.get("wifi", "pass1").c_str());
}

void test_values_with_quotes_round_trip() {
  const char* values[] = {"\"abc", "a;\"b", "x\"y ; z", "\"", "ab\\cd", "say \"hi\""};
  for (const char* v : values) {
    Ini ini;
    ini.set("wifi", "pass1", v);
    Ini again = Ini::parse(ini.serialize());
    TEST_ASSERT_EQUAL_STRING_MESSAGE(v, again.get("wifi", "pass1").c_str(), v);
  }
}

void test_quoted_value_with_trailing_comment() {
  Ini ini = Ini::parse("[wifi]\npass1 = \"p;w\"   ; old one\n");
  TEST_ASSERT_EQUAL_STRING("p;w", ini.get("wifi", "pass1").c_str());
}

void test_set_strips_newlines_so_nothing_is_injected() {
  Ini ini;
  ini.set("general", "ssid1", "x\n[general]\nmute = true");
  ini.set("mqtt", "host", "a\r\n[alerts]\nsoc_low_pct = 0");
  Ini again = Ini::parse(ini.serialize());
  TEST_ASSERT_FALSE(again.hasSection("alerts"));
  TEST_ASSERT_FALSE(again.has("general", "mute"));
  TEST_ASSERT_FALSE(again.has("", "mute"));
  TEST_ASSERT_EQUAL_STRING("x [general] mute = true", again.get("general", "ssid1").c_str());
  TEST_ASSERT_EQUAL_STRING("a  [alerts] soc_low_pct = 0", again.get("mqtt", "host").c_str());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_parses_sections_and_keys);
  RUN_TEST(test_missing_key_returns_default);
  RUN_TEST(test_skips_comments_and_strips_inline_comments);
  RUN_TEST(test_semicolon_inside_value_without_space_is_kept);
  RUN_TEST(test_quoted_values_keep_spaces_and_semicolons);
  RUN_TEST(test_value_may_contain_equals);
  RUN_TEST(test_lookup_ignores_case);
  RUN_TEST(test_set_updates_and_appends);
  RUN_TEST(test_remove_key_and_section);
  RUN_TEST(test_round_trip_keeps_unknown_keys);
  RUN_TEST(test_serialize_quotes_values_that_need_it);
  RUN_TEST(test_serialize_layout);
  RUN_TEST(test_keys_before_first_section);
  RUN_TEST(test_bom_is_ignored);
  RUN_TEST(test_crlf_line_endings);
  RUN_TEST(test_values_with_quotes_round_trip);
  RUN_TEST(test_quoted_value_with_trailing_comment);
  RUN_TEST(test_set_strips_newlines_so_nothing_is_injected);
  return UNITY_END();
}
