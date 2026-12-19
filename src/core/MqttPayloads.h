#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include "BatteryReading.h"

namespace bms::mqtt {

// PubSubClient rejects a publish when bufferSize < 5 + 2 + topicLen + payloadLen.
constexpr size_t kMqttBufferSize = 2048;
constexpr size_t kMqttFrameOverhead = 7;

struct Message {
  std::string topic;
  std::string payload;
};

std::string macId(const std::string& mac);  // "aa:bb:..." -> "aabb..."
std::string statusTopic(const std::string& deviceId);
std::string stateTopic(const std::string& deviceId, const std::string& mac);
std::string stateJson(const BatteryReading& r, const std::string& isoTime);
// Home Assistant discovery: 14 sensors, plus cell min/max/spread and one per cell when cellCount > 0.
std::vector<Message> discovery(const std::string& deviceId, const std::string& name, const std::string& mac,
                               uint8_t cellCount, int expireAfterS);

}  // namespace bms::mqtt
