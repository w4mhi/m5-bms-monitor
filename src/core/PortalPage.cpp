#include "PortalPage.h"
#include <cstdio>
#include <cstdlib>

namespace bms::portal {
namespace {

const char* kHead =
    "<!DOCTYPE html><html><head><meta charset=utf-8>"
    "<meta name=viewport content='width=device-width,initial-scale=1'><title>BMS Monitor setup</title>"
    "<style>body{font-family:sans-serif;max-width:420px;margin:auto;padding:12px}"
    "label{display:block;margin-top:10px}input{width:100%;padding:8px;box-sizing:border-box}"
    "input[type=checkbox],input[type=radio]{width:auto}button{margin-top:16px;padding:12px;width:100%}"
    ".notice{color:#b00}"
    "</style></head><body><h2>BMS Monitor setup</h2>";

bool hasControlChar(const std::string& s) {
  for (char c : s)
    if (static_cast<unsigned char>(c) < 0x20 || c == 0x7F) return true;
  return false;
}

using Form = std::map<std::string, std::string>;

std::string field(const Form& form, const char* key) {
  auto it = form.find(key);
  return it == form.end() ? std::string() : it->second;
}

// The submitted MQTT fields over m, all but the password. Missing checkboxes mean "off"; a port that is empty or
// not 1..65535 keeps m's.
void applyTypedMqtt(MqttSettings& m, const Form& form) {
  m.enabled = form.count("mqtt_enabled") > 0;
  m.host = field(form, "mqtt_host");
  const std::string portStr = field(form, "mqtt_port");
  if (!portStr.empty()) {
    char* end = nullptr;
    const long port = std::strtol(portStr.c_str(), &end, 10);
    if (*end == '\0' && port >= 1 && port <= 65535) m.port = static_cast<uint16_t>(port);
  }
  m.user = field(form, "mqtt_user");
  m.on_battery = form.count("mqtt_on_battery") > 0;
}

}  // namespace

std::string htmlEscape(const std::string& s) {
  std::string out;
  for (char c : s) {
    switch (c) {
      case '&': out += "&amp;"; break;
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      case '"': out += "&quot;"; break;
      case '\'': out += "&#39;"; break;
      default: out += c;
    }
  }
  return out;
}

std::string hotspotPassword(uint32_t (*rnd)()) {
  const uint64_t hi = rnd();
  const uint64_t v = ((hi << 32) | rnd()) % 100000000ULL;
  char buf[9];
  std::snprintf(buf, sizeof buf, "%08u", static_cast<unsigned>(v));
  return buf;
}

const char* resultMessage(ApplyResult r) {
  switch (r) {
    case ApplyResult::Saved: return "";
    case ApplyResult::NeedsReplaceChoice:
      return "The list of saved networks is full. Choose the network to replace, enter the password again, and save.";
    case ApplyResult::Invalid:
      return "Nothing was saved. A network name is at most 32 characters, a WiFi password is 8 to 64 characters (or empty for an open network), "
             "and no field may contain control characters. MQTT host is at most 253 characters, user and password at most 128.";
    case ApplyResult::BrokerNeedsPassword:
      return "Broker changed: enter its password.";
  }
  return "";
}

std::string formPage(const Settings& s, const std::vector<std::string>& visible, const std::string& notice,
                     const std::string& pendingSsid) {
  std::string h = kHead;
  if (!notice.empty()) h += "<p class=notice>" + htmlEscape(notice) + "</p>";
  h += "<form method=post action=/save><h3>WiFi</h3>";
  h += "<label>Network<input name=ssid list=nets autocomplete=off";
  if (!pendingSsid.empty()) h += " value=\"" + htmlEscape(pendingSsid) + "\"";
  h += "></label><datalist id=nets>";
  for (const auto& n : visible) h += "<option value=\"" + htmlEscape(n) + "\">";
  h += "</datalist><label>Password<input name=pass type=password></label>";
  if (!s.wifi.empty()) {
    h += "<p>Saved networks (" + std::to_string(s.wifi.size()) + "/" + std::to_string(kMaxWifi) + "):</p>";
    if (static_cast<int>(s.wifi.size()) >= kMaxWifi) {
      h += "<p>If you add a new network, choose the one to replace:</p>";
      for (size_t i = 0; i < s.wifi.size(); i++)
        h += "<label><input type=radio name=replace value=" + std::to_string(i) +
             "> " + htmlEscape(s.wifi[i].ssid) + "</label>";
    } else {
      h += "<ul>";
      for (const auto& w : s.wifi) h += "<li>" + htmlEscape(w.ssid) + "</li>";
      h += "</ul>";
    }
  }
  const MqttSettings& m = s.mqtt;
  h += "<h3>MQTT (Home Assistant)</h3>";
  h += std::string("<label><input type=checkbox name=mqtt_enabled") + (m.enabled ? " checked" : "") +
       "> Enabled</label>";
  h += "<label>Broker host<input name=mqtt_host value=\"" + htmlEscape(m.host) + "\"></label>";
  h += "<label>Port<input name=mqtt_port type=number value=\"" + std::to_string(m.port) + "\"></label>";
  h += "<label>User<input name=mqtt_user value=\"" + htmlEscape(m.user) + "\"></label>";
  h += "<label>Password (leave empty to keep)<input name=mqtt_pass type=password></label>";
  h += std::string("<label><input type=checkbox name=mqtt_on_battery") + (m.on_battery ? " checked" : "") +
       "> Publish while on battery</label>";
  h += "<button type=submit>Save</button></form></body></html>";
  return h;
}

std::string savedPage(const std::string& message) {
  return std::string(kHead) + "<p>" + htmlEscape(message) + "</p></body></html>";
}

const char* savedMessage(bool homeMode) {
  return homeMode ? "Saved. MQTT changes apply in a few seconds; a WiFi change is used the next time the monitor joins that network."
                  : "Saved. The monitor will now join the network.";
}

std::string codePage(const std::string& notice) {
  std::string h = kHead;
  if (!notice.empty()) h += "<p class=notice>" + htmlEscape(notice) + "</p>";
  h += "<form method=post action=/unlock><p>Enter the code shown on the monitor.</p>"
       "<input name=code inputmode=numeric autocomplete=one-time-code maxlength=9 autofocus>"
       "<button type=submit>Open</button></form></body></html>";
  return h;
}

ApplyResult applyForm(Settings& settings, const Form& form) {
  Settings s = settings;  // applied to the caller's settings only when the form is accepted
  const std::string ssid = field(form, "ssid");
  const std::string wpass = field(form, "pass");
  const std::string host = field(form, "mqtt_host");
  const std::string muser = field(form, "mqtt_user");
  const std::string mpass = field(form, "mqtt_pass");
  for (const std::string* f : {&ssid, &wpass, &host, &muser, &mpass})
    if (hasControlChar(*f)) return ApplyResult::Invalid;
  if (host.size() > 253 || muser.size() > 128 || mpass.size() > 128) return ApplyResult::Invalid;

  const MqttSettings old = s.mqtt;
  applyTypedMqtt(s.mqtt, form);
  const bool brokerChanged = s.mqtt.host != old.host || s.mqtt.user != old.user || s.mqtt.port != old.port;
  bool passCleared = false;
  if (!mpass.empty()) {
    s.mqtt.pass = mpass;
  } else if (brokerChanged && !s.mqtt.pass.empty()) {
    s.mqtt.pass.clear();
    passCleared = true;
  }

  if (!ssid.empty()) {
    const std::string& pass = wpass;
    if (ssid.size() > 32 || (!pass.empty() && (pass.size() < 8 || pass.size() > 64))) return ApplyResult::Invalid;
    if (s.addOrUpdateWifi(ssid, pass) == WifiAddResult::Full) {
      const std::string rep = field(form, "replace");
      if (rep.empty() || rep.size() > 3 || rep.find_first_not_of("0123456789") != std::string::npos)
        return ApplyResult::NeedsReplaceChoice;
      const unsigned long idx = std::strtoul(rep.c_str(), nullptr, 10);
      if (idx >= s.wifi.size() || !s.replaceWifi(idx, ssid, pass)) return ApplyResult::NeedsReplaceChoice;
    }
  }
  settings = std::move(s);
  return passCleared ? ApplyResult::BrokerNeedsPassword : ApplyResult::Saved;
}

std::string pendingSsid(ApplyResult r, const std::string& typed) {
  return r == ApplyResult::Saved || r == ApplyResult::BrokerNeedsPassword ? std::string() : typed;
}

std::string reshowPage(const Settings& s, const std::vector<std::string>& visible, ApplyResult r, const Form& form) {
  Settings shown = s;  // a copy for the page only; the password is never taken from the form
  applyTypedMqtt(shown.mqtt, form);
  std::string notice = resultMessage(r);
  if (!field(form, "mqtt_pass").empty()) notice += " Enter the MQTT password again.";
  return formPage(shown, visible, notice, pendingSsid(r, field(form, "ssid")));
}

}  // namespace bms::portal
