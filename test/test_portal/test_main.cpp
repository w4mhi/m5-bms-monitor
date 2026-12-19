#include <unity.h>
#include "core/PortalPage.h"

using namespace bms;

void setUp() {}
void tearDown() {}

static bool contains(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }

void test_html_escape() {
  TEST_ASSERT_EQUAL_STRING("a&amp;b&lt;c&gt;&quot;d&#39;", portal::htmlEscape("a&b<c>\"d'").c_str());
}

void test_form_lists_visible_networks_escaped() {
  Settings s;
  const std::string page = portal::formPage(s, {"Home", "<evil>"});
  TEST_ASSERT_TRUE(contains(page, "<option value=\"Home\">"));
  TEST_ASSERT_TRUE(contains(page, "&lt;evil&gt;"));
  TEST_ASSERT_FALSE(contains(page, "<evil>"));
}

void test_saved_message_per_mode() {
  TEST_ASSERT_EQUAL_STRING("Saved. The monitor will now join the network.", portal::savedMessage(false));
  TEST_ASSERT_EQUAL_STRING(
      "Saved. MQTT changes apply in a few seconds; a WiFi change is used the next time the monitor joins that network.",
      portal::savedMessage(true));
}

void test_form_never_shows_saved_passwords() {
  Settings s;
  s.addOrUpdateWifi("Home", "wifisecret");
  s.mqtt.pass = "mqttsecret";
  const std::string page = portal::formPage(s, {});
  TEST_ASSERT_FALSE(contains(page, "wifisecret"));
  TEST_ASSERT_FALSE(contains(page, "mqttsecret"));
  TEST_ASSERT_TRUE(contains(page, "Home"));
}

void test_full_list_offers_replacement() {
  Settings s;
  for (int i = 0; i < kMaxWifi; i++) s.addOrUpdateWifi("Net" + std::to_string(i), "p");
  const std::string page = portal::formPage(s, {});
  TEST_ASSERT_TRUE(contains(page, "name=replace value=7"));
}

void test_apply_adds_network_and_mqtt() {
  Settings s;
  s.mqtt = {false, "10.0.0.2", 1884, "ha", "old", false};
  auto r = portal::applyForm(s, {{"ssid", "Home"},
                                 {"pass", "password"},
                                 {"mqtt_enabled", "on"},
                                 {"mqtt_host", "10.0.0.2"},
                                 {"mqtt_port", "1884"},
                                 {"mqtt_user", "ha"},
                                 {"mqtt_pass", ""}});
  TEST_ASSERT_EQUAL(static_cast<int>(portal::ApplyResult::Saved), static_cast<int>(r));
  TEST_ASSERT_EQUAL(1, s.wifi.size());
  TEST_ASSERT_EQUAL_STRING("password", s.wifi[0].pass.c_str());
  TEST_ASSERT_TRUE(s.mqtt.enabled);
  TEST_ASSERT_EQUAL_STRING("10.0.0.2", s.mqtt.host.c_str());
  TEST_ASSERT_EQUAL(1884, s.mqtt.port);
  TEST_ASSERT_EQUAL_STRING("ha", s.mqtt.user.c_str());
  TEST_ASSERT_EQUAL_STRING("old", s.mqtt.pass.c_str());  // empty keeps the saved password
  TEST_ASSERT_FALSE(s.mqtt.on_battery);                   // unchecked box
}

void test_apply_updates_known_network() {
  Settings s;
  s.addOrUpdateWifi("Home", "a");
  portal::applyForm(s, {{"ssid", "Home"}, {"pass", "password2"}});
  TEST_ASSERT_EQUAL(1, s.wifi.size());
  TEST_ASSERT_EQUAL_STRING("password2", s.wifi[0].pass.c_str());
}

void test_apply_full_list_needs_choice_then_replaces() {
  Settings s;
  for (int i = 0; i < kMaxWifi; i++) s.addOrUpdateWifi("Net" + std::to_string(i), "p");
  auto r = portal::applyForm(s, {{"ssid", "Cafe"}, {"pass", "password3"}});
  TEST_ASSERT_EQUAL(static_cast<int>(portal::ApplyResult::NeedsReplaceChoice), static_cast<int>(r));
  TEST_ASSERT_EQUAL_STRING("Net2", s.wifi[2].ssid.c_str());
  r = portal::applyForm(s, {{"ssid", "Cafe"}, {"pass", "password3"}, {"replace", "2"}});
  TEST_ASSERT_EQUAL(static_cast<int>(portal::ApplyResult::Saved), static_cast<int>(r));
  TEST_ASSERT_EQUAL_STRING("Cafe", s.wifi[2].ssid.c_str());
}

static Settings fullSettings() {
  Settings s;
  for (int i = 0; i < kMaxWifi; i++) s.addOrUpdateWifi("Net" + std::to_string(i), "p");
  return s;
}
static int R(portal::ApplyResult r) { return static_cast<int>(r); }

void test_replace_radios_not_preselected() {
  Settings s = fullSettings();
  const std::string page = portal::formPage(s, {});
  TEST_ASSERT_TRUE(contains(page, "name=replace value=0"));
  TEST_ASSERT_FALSE(contains(page, "name=replace value=0 checked"));
}

void test_replace_index_must_be_valid() {
  Settings s = fullSettings();
  for (const char* rep : {"abc", "99", ""}) {
    auto r = portal::applyForm(s, {{"ssid", "Cafe"}, {"pass", "password1"}, {"replace", rep}});
    TEST_ASSERT_EQUAL(R(portal::ApplyResult::NeedsReplaceChoice), R(r));
    TEST_ASSERT_EQUAL_STRING("Net0", s.wifi[0].ssid.c_str());
  }
}

void test_invalid_wifi_entries_rejected() {
  Settings s;
  TEST_ASSERT_EQUAL(R(portal::ApplyResult::Invalid),
                    R(portal::applyForm(s, {{"ssid", std::string(33, 'x')}, {"pass", "password1"}})));
  TEST_ASSERT_EQUAL(0, s.wifi.size());
  TEST_ASSERT_EQUAL(R(portal::ApplyResult::Invalid), R(portal::applyForm(s, {{"ssid", "Home"}, {"pass", "short"}})));
  TEST_ASSERT_EQUAL(R(portal::ApplyResult::Invalid),
                    R(portal::applyForm(s, {{"ssid", "Home"}, {"pass", std::string(65, 'p')}})));
  TEST_ASSERT_EQUAL(R(portal::ApplyResult::Saved), R(portal::applyForm(s, {{"ssid", "Open"}, {"pass", ""}})));
  TEST_ASSERT_EQUAL(R(portal::ApplyResult::Saved),
                    R(portal::applyForm(s, {{"ssid", "Hex"}, {"pass", std::string(64, 'f')}})));
  TEST_ASSERT_EQUAL(2, s.wifi.size());
}

void test_nothing_applied_when_choice_needed() {
  Settings s = fullSettings();
  auto r = portal::applyForm(
      s, {{"ssid", "Cafe"}, {"pass", "password1"}, {"mqtt_enabled", "on"}, {"mqtt_host", "10.0.0.9"}});
  TEST_ASSERT_EQUAL(R(portal::ApplyResult::NeedsReplaceChoice), R(r));
  TEST_ASSERT_EQUAL_STRING("", s.mqtt.host.c_str());  // nothing is applied until the form is complete
  TEST_ASSERT_FALSE(s.mqtt.enabled);
}

void test_bad_port_keeps_saved() {
  Settings s;
  s.mqtt.port = 1884;
  portal::applyForm(s, {{"mqtt_port", "70000"}});
  TEST_ASSERT_EQUAL(1884, s.mqtt.port);
  portal::applyForm(s, {{"mqtt_port", "12ab"}});
  TEST_ASSERT_EQUAL(1884, s.mqtt.port);
  portal::applyForm(s, {{"mqtt_port", ""}});
  TEST_ASSERT_EQUAL(1884, s.mqtt.port);
  portal::applyForm(s, {{"mqtt_port", "1885"}});
  TEST_ASSERT_EQUAL(1885, s.mqtt.port);
}

void test_form_prefill_and_notice() {
  Settings s;
  const std::string page = portal::formPage(s, {}, "Full <list>", "Caf<e");
  TEST_ASSERT_TRUE(contains(page, "value=\"Caf&lt;e\""));
  TEST_ASSERT_TRUE(contains(page, "Full &lt;list&gt;"));
  TEST_ASSERT_FALSE(contains(portal::formPage(s, {}), "class=notice"));
}

void test_result_messages() {
  TEST_ASSERT_EQUAL_STRING("", portal::resultMessage(portal::ApplyResult::Saved));
  TEST_ASSERT_TRUE(portal::resultMessage(portal::ApplyResult::NeedsReplaceChoice)[0] != 0);
  TEST_ASSERT_TRUE(portal::resultMessage(portal::ApplyResult::Invalid)[0] != 0);
}

void test_control_characters_are_rejected() {
  Settings s;
  s.mqtt.host = "keep";
  TEST_ASSERT_EQUAL(R(portal::ApplyResult::Invalid),
                    R(portal::applyForm(s, {{"ssid", "x\n[general]\nmute = true"}, {"pass", "password1"}})));
  TEST_ASSERT_EQUAL(0, s.wifi.size());
  TEST_ASSERT_EQUAL(R(portal::ApplyResult::Invalid),
                    R(portal::applyForm(s, {{"mqtt_host", "evil.example\n[alerts]\nsoc_low_pct = 0"}})));
  TEST_ASSERT_EQUAL_STRING("keep", s.mqtt.host.c_str());
  for (const char* k : {"mqtt_user", "mqtt_pass", "pass"}) {
    TEST_ASSERT_EQUAL(R(portal::ApplyResult::Invalid), R(portal::applyForm(s, {{k, "a\rb"}})));
    TEST_ASSERT_EQUAL(R(portal::ApplyResult::Invalid), R(portal::applyForm(s, {{k, std::string("a\x7f", 2)}})));
    TEST_ASSERT_EQUAL(R(portal::ApplyResult::Invalid), R(portal::applyForm(s, {{k, std::string("a\0b", 3)}})));
  }
}

void test_mqtt_field_lengths_are_limited() {
  Settings s;
  TEST_ASSERT_EQUAL(R(portal::ApplyResult::Invalid),
                    R(portal::applyForm(s, {{"mqtt_host", std::string(254, 'h')}})));
  TEST_ASSERT_EQUAL(R(portal::ApplyResult::Invalid), R(portal::applyForm(s, {{"mqtt_user", std::string(129, 'u')}})));
  TEST_ASSERT_EQUAL(R(portal::ApplyResult::Invalid), R(portal::applyForm(s, {{"mqtt_pass", std::string(129, 'p')}})));
  TEST_ASSERT_EQUAL(R(portal::ApplyResult::Saved),
                    R(portal::applyForm(s, {{"mqtt_host", std::string(253, 'h')},
                                            {"mqtt_user", std::string(128, 'u')},
                                            {"mqtt_pass", std::string(128, 'p')}})));
}

void test_same_broker_empty_password_keeps_it() {
  Settings s;
  s.mqtt.host = "10.0.0.2";
  s.mqtt.port = 1883;
  s.mqtt.user = "ha";
  s.mqtt.pass = "secret";
  auto r = portal::applyForm(s, {{"mqtt_host", "10.0.0.2"}, {"mqtt_port", "1883"}, {"mqtt_user", "ha"}});
  TEST_ASSERT_EQUAL(R(portal::ApplyResult::Saved), R(r));
  TEST_ASSERT_EQUAL_STRING("secret", s.mqtt.pass.c_str());
}

void test_changed_broker_empty_password_clears_it() {
  for (const char* field : {"host", "port", "user"}) {
    Settings s;
    s.mqtt.host = "10.0.0.2";
    s.mqtt.port = 1883;
    s.mqtt.user = "ha";
    s.mqtt.pass = "secret";
    std::map<std::string, std::string> form = {{"mqtt_host", "10.0.0.2"}, {"mqtt_port", "1883"}, {"mqtt_user", "ha"}};
    if (std::string(field) == "host") form["mqtt_host"] = "evil.example";
    if (std::string(field) == "port") form["mqtt_port"] = "1884";
    if (std::string(field) == "user") form["mqtt_user"] = "other";
    auto r = portal::applyForm(s, form);
    TEST_ASSERT_EQUAL(R(portal::ApplyResult::BrokerNeedsPassword), R(r));
    TEST_ASSERT_EQUAL_STRING("", s.mqtt.pass.c_str());
    TEST_ASSERT_TRUE(portal::resultMessage(r)[0] != 0);
  }
}

void test_changed_broker_with_password_is_saved() {
  Settings s;
  s.mqtt.host = "10.0.0.2";
  s.mqtt.pass = "secret";
  auto r = portal::applyForm(s, {{"mqtt_host", "10.0.0.3"}, {"mqtt_pass", "newpass"}});
  TEST_ASSERT_EQUAL(R(portal::ApplyResult::Saved), R(r));
  TEST_ASSERT_EQUAL_STRING("newpass", s.mqtt.pass.c_str());
}

void test_invalid_wifi_leaves_mqtt_unchanged() {
  Settings s;
  s.mqtt = {true, "10.0.0.2", 1883, "ha", "secret", false};
  auto r = portal::applyForm(s, {{"ssid", "Home"}, {"pass", "short"}, {"mqtt_host", "other"}, {"mqtt_user", "x"}});
  TEST_ASSERT_EQUAL(R(portal::ApplyResult::Invalid), R(r));
  TEST_ASSERT_EQUAL_STRING("10.0.0.2", s.mqtt.host.c_str());
  TEST_ASSERT_EQUAL_STRING("ha", s.mqtt.user.c_str());
  TEST_ASSERT_EQUAL_STRING("secret", s.mqtt.pass.c_str());
  TEST_ASSERT_TRUE(s.mqtt.enabled);
}

void test_second_submit_after_broker_change_keeps_wifi_password() {
  Settings s;
  s.addOrUpdateWifi("Home", "wifipass1");
  s.mqtt = {true, "10.0.0.2", 1883, "ha", "secret", false};
  auto r = portal::applyForm(s, {{"mqtt_enabled", "on"}, {"mqtt_host", "10.0.0.3"}, {"mqtt_port", "1883"}, {"mqtt_user", "ha"}});
  TEST_ASSERT_EQUAL(R(portal::ApplyResult::BrokerNeedsPassword), R(r));
  r = portal::applyForm(s, {{"ssid", ""}, {"pass", ""}, {"mqtt_enabled", "on"}, {"mqtt_host", "10.0.0.3"},
                            {"mqtt_port", "1883"}, {"mqtt_user", "ha"}, {"mqtt_pass", "newpass"}});
  TEST_ASSERT_EQUAL(R(portal::ApplyResult::Saved), R(r));
  TEST_ASSERT_EQUAL_STRING("wifipass1", s.wifi[0].pass.c_str());
  TEST_ASSERT_EQUAL_STRING("newpass", s.mqtt.pass.c_str());
}

void test_pending_ssid() {
  // After BrokerNeedsPassword the network is already saved: an empty name keeps its password on the next submit.
  TEST_ASSERT_EQUAL_STRING("", portal::pendingSsid(portal::ApplyResult::BrokerNeedsPassword, "Home").c_str());
  TEST_ASSERT_EQUAL_STRING("Cafe", portal::pendingSsid(portal::ApplyResult::NeedsReplaceChoice, "Cafe").c_str());
  TEST_ASSERT_EQUAL_STRING("Cafe", portal::pendingSsid(portal::ApplyResult::Invalid, "Cafe").c_str());
  TEST_ASSERT_EQUAL_STRING("", portal::pendingSsid(portal::ApplyResult::Saved, "Home").c_str());
}

void test_reshow_after_full_list_keeps_typed_mqtt() {
  Settings s = fullSettings();
  s.mqtt = {false, "10.0.0.2", 1883, "ha", "savedsecret", false};
  const std::map<std::string, std::string> form = {
      {"ssid", "Cafe"},      {"pass", "wifipass99"},  {"mqtt_enabled", "on"},       {"mqtt_host", "b<r>oker"},
      {"mqtt_port", "1884"}, {"mqtt_user", "u\"x"}, {"mqtt_pass", "typedpw7"}, {"mqtt_on_battery", "on"}};
  const auto r = portal::applyForm(s, form);
  TEST_ASSERT_EQUAL(R(portal::ApplyResult::NeedsReplaceChoice), R(r));
  const std::string page = portal::reshowPage(s, {}, r, form);
  TEST_ASSERT_TRUE(contains(page, "name=mqtt_host value=\"b&lt;r&gt;oker\""));
  TEST_ASSERT_TRUE(contains(page, "name=mqtt_port type=number value=\"1884\""));
  TEST_ASSERT_TRUE(contains(page, "name=mqtt_user value=\"u&quot;x\""));
  TEST_ASSERT_TRUE(contains(page, "name=mqtt_enabled checked"));
  TEST_ASSERT_TRUE(contains(page, "name=mqtt_on_battery checked"));
  TEST_ASSERT_TRUE(contains(page, "name=ssid list=nets autocomplete=off value=\"Cafe\""));
  TEST_ASSERT_TRUE(contains(page, portal::resultMessage(r)));
  TEST_ASSERT_TRUE(contains(page, "MQTT password again"));  // its field stays empty
  TEST_ASSERT_TRUE(contains(page, "<input name=mqtt_pass type=password>"));
  TEST_ASSERT_TRUE(contains(page, "<input name=pass type=password>"));
  TEST_ASSERT_FALSE(contains(page, "typedpw7"));
  TEST_ASSERT_FALSE(contains(page, "wifipass99"));
  TEST_ASSERT_FALSE(contains(page, "savedsecret"));
  TEST_ASSERT_FALSE(contains(page, "10.0.0.2"));
  TEST_ASSERT_EQUAL_STRING("10.0.0.2", s.mqtt.host.c_str());  // the saved settings are untouched
  TEST_ASSERT_EQUAL_STRING("savedsecret", s.mqtt.pass.c_str());
}

void test_reshow_after_invalid_keeps_typed_mqtt() {
  Settings s;
  s.mqtt = {true, "10.0.0.2", 1883, "ha", "savedsecret", true};
  const std::map<std::string, std::string> form = {
      {"ssid", "Home"}, {"pass", "short"}, {"mqtt_host", "10.0.0.9"}, {"mqtt_port", "1883"}, {"mqtt_user", "ha"}};
  const auto r = portal::applyForm(s, form);
  TEST_ASSERT_EQUAL(R(portal::ApplyResult::Invalid), R(r));
  const std::string page = portal::reshowPage(s, {}, r, form);
  TEST_ASSERT_TRUE(contains(page, "name=mqtt_host value=\"10.0.0.9\""));
  TEST_ASSERT_TRUE(contains(page, "name=mqtt_enabled>"));  // unticked in the form: shown unticked
  TEST_ASSERT_TRUE(contains(page, "name=mqtt_on_battery>"));
  TEST_ASSERT_TRUE(contains(page, "value=\"Home\""));
  TEST_ASSERT_FALSE(contains(page, "MQTT password again"));  // none was typed: the saved one still applies
  TEST_ASSERT_FALSE(contains(page, "short"));
  TEST_ASSERT_FALSE(contains(page, "savedsecret"));
}

void test_reshow_after_broker_change() {
  Settings s;
  s.addOrUpdateWifi("Home", "wifipass1");
  s.mqtt = {true, "10.0.0.2", 1883, "ha", "secret", false};
  const std::map<std::string, std::string> form = {
      {"ssid", "Home"},          {"pass", "wifipass2"}, {"mqtt_enabled", "on"},
      {"mqtt_host", "10.0.0.3"}, {"mqtt_port", "1883"}, {"mqtt_user", "ha"}};
  const auto r = portal::applyForm(s, form);
  TEST_ASSERT_EQUAL(R(portal::ApplyResult::BrokerNeedsPassword), R(r));
  const std::string page = portal::reshowPage(s, {}, r, form);
  TEST_ASSERT_TRUE(contains(page, "name=ssid list=nets autocomplete=off>"));  // the network is saved already
  TEST_ASSERT_TRUE(contains(page, "name=mqtt_host value=\"10.0.0.3\""));
  TEST_ASSERT_TRUE(contains(page, portal::resultMessage(r)));
  TEST_ASSERT_FALSE(contains(page, "wifipass"));
  TEST_ASSERT_FALSE(contains(page, "secret"));
}

void test_resubmit_after_reshow_never_keeps_password_for_new_broker() {
  // The re-shown form carries the typed new broker; submitted again without its password, the saved password is
  // still cleared, never sent to the new broker.
  Settings s = fullSettings();
  s.mqtt = {true, "10.0.0.2", 1883, "ha", "savedsecret", false};
  std::map<std::string, std::string> form = {
      {"ssid", "Cafe"},              {"pass", "wifipass99"}, {"mqtt_enabled", "on"},
      {"mqtt_host", "evil.example"}, {"mqtt_port", "1883"},  {"mqtt_user", "ha"}, {"mqtt_pass", "typedpw7"}};
  TEST_ASSERT_EQUAL(R(portal::ApplyResult::NeedsReplaceChoice), R(portal::applyForm(s, form)));
  form["mqtt_pass"] = "";  // the re-shown password field is empty
  form["replace"] = "3";
  TEST_ASSERT_EQUAL(R(portal::ApplyResult::BrokerNeedsPassword), R(portal::applyForm(s, form)));
  TEST_ASSERT_EQUAL_STRING("evil.example", s.mqtt.host.c_str());
  TEST_ASSERT_EQUAL_STRING("", s.mqtt.pass.c_str());
  TEST_ASSERT_EQUAL_STRING("Cafe", s.wifi[3].ssid.c_str());
}

static uint32_t g_seq[2];
static int g_seqPos;
static uint32_t nextSeq() { return g_seq[g_seqPos++ % 2]; }

void test_hotspot_password_is_eight_digits_with_leading_zeros() {
  g_seq[0] = 0; g_seq[1] = 42; g_seqPos = 0;
  TEST_ASSERT_EQUAL_STRING("00000042", portal::hotspotPassword(nextSeq).c_str());
  g_seq[0] = 0xFFFFFFFFu; g_seq[1] = 0xFFFFFFFFu; g_seqPos = 0;
  const std::string p = portal::hotspotPassword(nextSeq);
  TEST_ASSERT_EQUAL(8, p.size());
  TEST_ASSERT_EQUAL(std::string::npos, p.find_first_not_of("0123456789"));
  for (uint32_t i = 0; i < 1000; i++) {
    g_seq[0] = i * 2654435761u; g_seq[1] = i * 40503u + 7; g_seqPos = 0;
    const std::string q = portal::hotspotPassword(nextSeq);
    TEST_ASSERT_EQUAL(8, q.size());
    TEST_ASSERT_EQUAL(std::string::npos, q.find_first_not_of("0123456789"));
  }
}

void test_code_page() {
  const std::string page = portal::codePage("<x>");
  TEST_ASSERT_TRUE(contains(page, "action=/unlock"));
  TEST_ASSERT_TRUE(contains(page, "name=code"));
  TEST_ASSERT_TRUE(contains(page, "&lt;x&gt;"));
  TEST_ASSERT_FALSE(contains(page, "<x>"));
  TEST_ASSERT_TRUE(contains(page, "Enter the code shown on the monitor."));
  TEST_ASSERT_FALSE(contains(portal::codePage(""), "class=notice"));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_html_escape);
  RUN_TEST(test_form_lists_visible_networks_escaped);
  RUN_TEST(test_saved_message_per_mode);
  RUN_TEST(test_form_never_shows_saved_passwords);
  RUN_TEST(test_full_list_offers_replacement);
  RUN_TEST(test_apply_adds_network_and_mqtt);
  RUN_TEST(test_apply_updates_known_network);
  RUN_TEST(test_apply_full_list_needs_choice_then_replaces);
  RUN_TEST(test_replace_radios_not_preselected);
  RUN_TEST(test_replace_index_must_be_valid);
  RUN_TEST(test_invalid_wifi_entries_rejected);
  RUN_TEST(test_nothing_applied_when_choice_needed);
  RUN_TEST(test_bad_port_keeps_saved);
  RUN_TEST(test_form_prefill_and_notice);
  RUN_TEST(test_result_messages);
  RUN_TEST(test_control_characters_are_rejected);
  RUN_TEST(test_mqtt_field_lengths_are_limited);
  RUN_TEST(test_same_broker_empty_password_keeps_it);
  RUN_TEST(test_changed_broker_empty_password_clears_it);
  RUN_TEST(test_changed_broker_with_password_is_saved);
  RUN_TEST(test_invalid_wifi_leaves_mqtt_unchanged);
  RUN_TEST(test_second_submit_after_broker_change_keeps_wifi_password);
  RUN_TEST(test_hotspot_password_is_eight_digits_with_leading_zeros);
  RUN_TEST(test_pending_ssid);
  RUN_TEST(test_reshow_after_full_list_keeps_typed_mqtt);
  RUN_TEST(test_reshow_after_invalid_keeps_typed_mqtt);
  RUN_TEST(test_reshow_after_broker_change);
  RUN_TEST(test_resubmit_after_reshow_never_keeps_password_for_new_broker);
  RUN_TEST(test_code_page);
  return UNITY_END();
}
