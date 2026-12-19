#include "BmsClient.h"
#include <Arduino.h>
#include <NimBLEDevice.h>
#include <mutex>
#include "core/EcoWorthyProtocol.h"

namespace bms {
namespace {

constexpr uint32_t kConnectTimeoutMs = 15000;
constexpr uint32_t kReplyTimeoutMs = 3000;

std::mutex g_mutex;  // the notify callback runs on the NimBLE host task
proto::FrameAssembler g_assembler;

void onNotify(NimBLERemoteCharacteristic*, uint8_t* data, size_t len, bool) {
  std::lock_guard<std::mutex> lock(g_mutex);
  g_assembler.feed(data, len);
}

PollError exchange(NimBLERemoteCharacteristic* tx, uint8_t cmd, proto::Frame& out) {
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_assembler.reset();
  }
  const auto req = proto::buildRequest(cmd);
  if (!tx->writeValue(req.data(), req.size(), true)) return PollError::Timeout;
  const uint32_t start = millis();
  while (millis() - start < kReplyTimeoutMs) {
    {
      std::lock_guard<std::mutex> lock(g_mutex);
      if (g_assembler.complete()) {
        const auto status = g_assembler.result(out);
        if (status != proto::ParseStatus::Ok) return PollError::BadFrame;
        if (out.cmd == cmd) return PollError::None;
        g_assembler.reset();  // a late reply to an earlier command; keep waiting
      }
    }
    delay(20);
  }
  return PollError::Timeout;
}

}  // namespace

const char* pollErrorCode(PollError e) {
  switch (e) {
    case PollError::None: return "ok";
    case PollError::ConnectFailed: return "not_found";
    case PollError::NoService: return "no_service";
    case PollError::Timeout: return "timeout";
    case PollError::BadFrame: return "bad_checksum";
  }
  return "error";
}

PollResult pollBattery(const BatteryEntry& b) {
  PollResult res;
  NimBLEClient* client = NimBLEDevice::createClient();
  if (!client) {
    res.error = PollError::ConnectFailed;
    return res;
  }
  client->setConnectTimeout(kConnectTimeoutMs);
  do {
    if (!client->connect(NimBLEAddress(b.mac, b.addr_type))) {
      res.error = PollError::ConnectFailed;
      break;
    }
    res.rssi = static_cast<int8_t>(client->getRssi());
    NimBLERemoteService* svc = client->getService(proto::kServiceUuid);
    NimBLERemoteCharacteristic* tx = svc ? svc->getCharacteristic(proto::kWriteUuid) : nullptr;
    NimBLERemoteCharacteristic* rx = svc ? svc->getCharacteristic(proto::kNotifyUuid) : nullptr;
    if (!tx || !rx || !rx->subscribe(true, onNotify)) {
      res.error = PollError::NoService;
      break;
    }
    delay(200);
    proto::Frame frame;
    exchange(tx, proto::kCmdHandshake, frame);  // the battery echoes it; a missing echo is harmless
    if ((res.error = exchange(tx, proto::kCmdInfo, frame)) != PollError::None) break;
    if (!proto::decodeInfo(frame.payload, res.reading)) {
      res.error = PollError::BadFrame;
      break;
    }
    if ((res.error = exchange(tx, proto::kCmdCells, frame)) != PollError::None) break;
    proto::decodeCells(frame.payload, res.reading);
  } while (false);
  if (client->isConnected()) client->disconnect();
  NimBLEDevice::deleteClient(client);
  return res;
}

}  // namespace bms
