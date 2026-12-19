// WifiManager.cpp
#include "WifiManager.h"
#include <WiFi.h>
#include <algorithm>

namespace bms {

void WifiManager::initRadio() {
  // config.ini is the only credential source: never cache in ESP32 flash; reconnect policy is the app loop's.
  WiFi.persistent(false);
  WiFi.setAutoReconnect(false);
}

bool WifiManager::connect(const std::vector<WifiEntry>& known, uint32_t timeoutMs) {
  if (connected()) return true;
  if (known.empty()) return false;
  initRadio();
  if (WiFi.getMode() == WIFI_OFF) WiFi.mode(WIFI_STA);  // keep AP+STA when the portal runs
  const int n = WiFi.scanNetworks();
  std::vector<std::pair<std::string, int>> seen;
  for (int i = 0; i < n; i++) seen.emplace_back(WiFi.SSID(i).c_str(), WiFi.RSSI(i));
  WiFi.scanDelete();
  const uint32_t start = millis();
  for (int idx : rankKnownNetworks(known, seen)) {
    const uint32_t left = timeoutMs - std::min(timeoutMs, static_cast<uint32_t>(millis() - start));
    if (left == 0) break;
    const uint32_t attemptMs = std::min<uint32_t>(left, 10000);
    WiFi.begin(known[idx].ssid.c_str(), known[idx].pass.c_str());
    const uint32_t attemptStart = millis();
    while (millis() - attemptStart < attemptMs && WiFi.status() != WL_CONNECTED) delay(100);
    if (WiFi.status() == WL_CONNECTED) return true;
    WiFi.disconnect();
  }
  return false;
}

bool WifiManager::connected() const { return WiFi.status() == WL_CONNECTED; }

std::string WifiManager::ssid() const { return connected() ? WiFi.SSID().c_str() : ""; }

int WifiManager::rssi() const { return connected() ? WiFi.RSSI() : 0; }

std::string WifiManager::ip() const { return connected() ? WiFi.localIP().toString().c_str() : ""; }

void WifiManager::off() {
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
}

}  // namespace bms
