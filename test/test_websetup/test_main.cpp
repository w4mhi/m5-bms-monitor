#include <unity.h>
#include <string>
#include "core/WebSetup.h"

using namespace bms::websetup;

void setUp() {}
void tearDown() {}

static uint32_t g_seq[4] = {0xdeadbeef, 1, 0, 0xffffffff};
static int g_i = 0;
static uint32_t nextRnd() { return g_seq[g_i++]; }

void test_choose_mode() {
  TEST_ASSERT_EQUAL(static_cast<int>(Mode::Home), static_cast<int>(chooseMode(true)));
  TEST_ASSERT_EQUAL(static_cast<int>(Mode::Hotspot), static_cast<int>(chooseMode(false)));
}

void test_home_url() {
  TEST_ASSERT_EQUAL_STRING("http://192.168.1.50/?code=00000000", homeUrl("192.168.1.50", "00000000").c_str());
}

void test_wifi_qr() {
  TEST_ASSERT_EQUAL_STRING("WIFI:T:WPA;S:BMS-Monitor-Setup;P:48271903;;", wifiQr("BMS-Monitor-Setup", "48271903").c_str());
  TEST_ASSERT_EQUAL_STRING(R"(WIFI:T:WPA;S:a\;b\,c\:d\\e\"f;P:p\;w;;)", wifiQr("a;b,c:d\\e\"f", "p;w").c_str());
}

void test_group_code() {
  TEST_ASSERT_EQUAL_STRING("4827 1903", groupCode("48271903").c_str());
  TEST_ASSERT_EQUAL_STRING("123", groupCode("123").c_str());
}

void test_countdown() {
  TEST_ASSERT_EQUAL_STRING("10:00", countdown(600000).c_str());
  TEST_ASSERT_EQUAL_STRING("9:41", countdown(581000).c_str());
  TEST_ASSERT_EQUAL_STRING("0:01", countdown(1).c_str());
  TEST_ASSERT_EQUAL_STRING("0:01", countdown(1000).c_str());
  TEST_ASSERT_EQUAL_STRING("0:02", countdown(1001).c_str());
  TEST_ASSERT_EQUAL_STRING("0:00", countdown(0).c_str());
}

void test_session_token() {
  g_i = 0;
  TEST_ASSERT_EQUAL_STRING("deadbeef0000000100000000ffffffff", sessionToken(nextRnd).c_str());
}

void test_gate_closed() {
  Gate g;
  TEST_ASSERT_FALSE(g.isOpen());
  TEST_ASSERT_EQUAL(static_cast<int>(Gate::Result::Closed), static_cast<int>(g.tryCode("48271903")));
}

void test_gate_unlocks_ignoring_spaces() {
  Gate g;
  g.open("48271903", "t0k");
  TEST_ASSERT_TRUE(g.isOpen());
  TEST_ASSERT_EQUAL(static_cast<int>(Gate::Result::Unlocked), static_cast<int>(g.tryCode("4827 1903")));
}

void test_gate_wrong_codes_exhaust_and_reopen_resets() {
  Gate g;
  g.open("48271903", "t0k");
  for (int i = 1; i <= 4; i++) {
    TEST_ASSERT_EQUAL(static_cast<int>(Gate::Result::Wrong), static_cast<int>(g.tryCode("00000000")));
    TEST_ASSERT_EQUAL(5 - i, g.triesLeft());
  }
  TEST_ASSERT_EQUAL(static_cast<int>(Gate::Result::Exhausted), static_cast<int>(g.tryCode("00000000")));
  TEST_ASSERT_EQUAL(5, g.wrongCodes());
  g.open("48271903", "t0k");
  TEST_ASSERT_EQUAL(0, g.wrongCodes());
  TEST_ASSERT_EQUAL(5, g.triesLeft());
}

void test_gate_has_session() {
  Gate g;
  g.open("48271903", "t0k");
  TEST_ASSERT_TRUE(g.hasSession("a=1; bms_session=t0k; b=2"));
  TEST_ASSERT_TRUE(g.hasSession("bms_session=t0k"));
  TEST_ASSERT_TRUE(g.hasSession("  bms_session=t0k  "));
  TEST_ASSERT_FALSE(g.hasSession("bms_session=t0kX"));
  TEST_ASSERT_FALSE(g.hasSession("xbms_session=t0k"));
  TEST_ASSERT_FALSE(g.hasSession(""));
  g.close();
  TEST_ASSERT_FALSE(g.isOpen());
  TEST_ASSERT_FALSE(g.hasSession("bms_session=t0k"));
  g.open("48271903", "");
  TEST_ASSERT_FALSE(g.hasSession("bms_session="));
}

void test_gate_closed_after_close() {
  Gate g;
  g.open("48271903", "t0k");
  g.close();
  TEST_ASSERT_EQUAL(static_cast<int>(Gate::Result::Closed), static_cast<int>(g.tryCode("48271903")));
}

void test_gate_empty_code_is_wrong() {
  Gate g;
  g.open("48271903", "t0k");
  TEST_ASSERT_EQUAL(static_cast<int>(Gate::Result::Wrong), static_cast<int>(g.tryCode("")));
  TEST_ASSERT_EQUAL(1, g.wrongCodes());
  TEST_ASSERT_EQUAL(4, g.triesLeft());
}

void test_gate_session_token_length_and_char() {
  Gate g;
  g.open("48271903", "t0k");
  TEST_ASSERT_FALSE(g.hasSession("bms_session=t0"));
  TEST_ASSERT_FALSE(g.hasSession("bms_session=t0kk"));
  TEST_ASSERT_FALSE(g.hasSession("bms_session=t0x"));
}

void test_gate_set_cookie_value() {
  Gate g;
  g.open("48271903", "t0k");
  TEST_ASSERT_EQUAL_STRING("bms_session=t0k; Path=/; HttpOnly; SameSite=Strict", g.setCookieValue().c_str());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_choose_mode);
  RUN_TEST(test_home_url);
  RUN_TEST(test_wifi_qr);
  RUN_TEST(test_group_code);
  RUN_TEST(test_countdown);
  RUN_TEST(test_session_token);
  RUN_TEST(test_gate_closed);
  RUN_TEST(test_gate_unlocks_ignoring_spaces);
  RUN_TEST(test_gate_wrong_codes_exhaust_and_reopen_resets);
  RUN_TEST(test_gate_has_session);
  RUN_TEST(test_gate_closed_after_close);
  RUN_TEST(test_gate_empty_code_is_wrong);
  RUN_TEST(test_gate_session_token_length_and_char);
  RUN_TEST(test_gate_set_cookie_value);
  return UNITY_END();
}
