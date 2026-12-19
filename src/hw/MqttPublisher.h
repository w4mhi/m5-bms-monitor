// MqttPublisher.h
#pragma once
#include <PubSubClient.h>
#include <WiFi.h>
#include <set>
#include <string>
#include "core/BatteryReading.h"
#include "core/Settings.h"

namespace bms {

class MqttPublisher {
 public:
  MqttPublisher();
  void setDeviceId(const std::string& id) { deviceId_ = id; }
  const std::string& deviceId() const { return deviceId_; }
  bool connect(const MqttSettings& m);  // no-op when connected; false when disabled or unreachable
  bool connected() { return client_.connected(); }
  // Sends discovery the first time per battery and cell count in a session, then the state.
  bool publishBattery(const BatteryEntry& b, const BatteryReading& r, const std::string& isoTime, int expireAfterS);
  void loop() { client_.loop(); }
  void disconnect();

 private:
  WiFiClient net_;
  PubSubClient client_;
  std::string deviceId_;
  std::string host_;  // PubSubClient keeps a pointer to the host string
  std::set<std::string> announced_;
};

}  // namespace bms
