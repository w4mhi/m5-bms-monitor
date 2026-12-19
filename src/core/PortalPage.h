#pragma once
#include <map>
#include <string>
#include <vector>
#include "Settings.h"

namespace bms::portal {

std::string htmlEscape(const std::string& s);

enum class ApplyResult { Saved, NeedsReplaceChoice, Invalid, BrokerNeedsPassword };

// "" for Saved; a short user-facing explanation otherwise.
const char* resultMessage(ApplyResult r);

// A fresh 8-digit WPA2 password for the setup hotspot (leading zeros kept). rnd returns 32 random bits.
std::string hotspotPassword(uint32_t (*rnd)());

// notice: shown above the form (escaped) when non-empty.
// pendingSsid: pre-fills the network field (escaped) when non-empty.
std::string formPage(const Settings& s, const std::vector<std::string>& visibleSsids,
                     const std::string& notice = "", const std::string& pendingSsid = "");
std::string savedPage(const std::string& message);
// The text of the saved page: the hotspot joins the network next; on the home WiFi a WiFi change waits for the next join.
const char* savedMessage(bool homeMode);
// A page asking for the code shown on the monitor: one numeric field posting to /unlock. notice (escaped) above it.
std::string codePage(const std::string& notice);

// Applies a submitted form. An empty ssid leaves the WiFi list alone; an empty mqtt_pass
// keeps the saved MQTT password, unless the broker host, port or user changed: then the
// saved password is cleared (never sent to a new broker) and the result is
// BrokerNeedsPassword (the changes are applied; re-show the form with an empty ssid).
// Missing checkboxes mean "off". For Invalid and NeedsReplaceChoice nothing is applied.
ApplyResult applyForm(Settings& s, const std::map<std::string, std::string>& form);

// The network name a re-shown form pre-fills: the typed one, except after BrokerNeedsPassword (the network is
// already saved: an empty name keeps its password on the next submit) and Saved (nothing is re-shown).
std::string pendingSsid(ApplyResult r, const std::string& typed);

// The form re-shown after a submit that was not Saved, over the saved settings s: the reason, the network name
// (pendingSsid) and every MQTT field as typed except the password, so a rejected submit loses none of them.
// Password inputs stay empty; when an MQTT password was typed, the notice asks for it again.
std::string reshowPage(const Settings& s, const std::vector<std::string>& visible, ApplyResult r,
                       const std::map<std::string, std::string>& form);

}  // namespace bms::portal
