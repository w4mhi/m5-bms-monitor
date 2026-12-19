// MqttPublisher.cpp
#include "MqttPublisher.h"
#include "core/MqttPayloads.h"

namespace bms {

MqttPublisher::MqttPublisher() : client_(net_) {
  client_.setBufferSize(mqtt::kMqttBufferSize);
  client_.setKeepAlive(60);
  client_.setSocketTimeout(5);
}

bool MqttPublisher::connect(const MqttSettings& m) {
  if (client_.connected()) return true;
  if (!m.enabled || m.host.empty()) return false;
  host_ = m.host;
  client_.setServer(host_.c_str(), m.port);
  const std::string status = mqtt::statusTopic(deviceId_);
  const std::string clientId = "bms-monitor-" + deviceId_;
  const bool ok = client_.connect(clientId.c_str(), m.user.empty() ? nullptr : m.user.c_str(),
                                  m.user.empty() ? nullptr : m.pass.c_str(), status.c_str(), 0, true, "offline");
  if (ok) {
    if (!client_.publish(status.c_str(), "online", true)) Serial.println("mqtt online publish FAILED");
    announced_.clear();
  }
  Serial.printf("mqtt %s:%u %s\n", host_.c_str(), m.port, ok ? "connected" : "FAILED");
  return ok;
}

bool MqttPublisher::publishBattery(const BatteryEntry& b, const BatteryReading& r, const std::string& isoTime,
                                   int expireAfterS) {
  if (!client_.connected()) return false;
  const std::string key = b.mac + "/" + std::to_string(r.cell_count) + "/" + std::to_string(expireAfterS);
  if (!announced_.count(key)) {
    bool allOk = true;
    for (const auto& msg : mqtt::discovery(deviceId_, b.name, b.mac, r.cell_count, expireAfterS))
      allOk &= client_.publish(msg.topic.c_str(), msg.payload.c_str(), true);
    if (!allOk) {
      Serial.printf("mqtt discovery FAILED for %s\n", b.name.c_str());
      return false;
    }
    announced_.insert(key);
  }
  const std::string state = mqtt::stateJson(r, isoTime);
  return client_.publish(mqtt::stateTopic(deviceId_, b.mac).c_str(), state.c_str(), true);
}

void MqttPublisher::disconnect() {
  if (!client_.connected()) return;
  client_.publish(mqtt::statusTopic(deviceId_).c_str(), "offline", true);
  client_.disconnect();
}

}  // namespace bms
