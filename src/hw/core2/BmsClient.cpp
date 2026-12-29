#include "hw/BmsClient.h"
#include <Arduino.h>
#include <NimBLEDevice.h>
#include "hw/BmsExchange.h"

namespace bms {
namespace {

constexpr uint32_t kConnectTimeoutMs = 15000;

BmsExchange g_exchange;

void onNotify(NimBLERemoteCharacteristic*, uint8_t* data, size_t len, bool) { g_exchange.feed(data, len); }

}  // namespace

void beginBluetooth() { NimBLEDevice::init("BMS-Monitor"); }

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
    res.error = g_exchange.run([tx](const uint8_t* d, size_t n) { return tx->writeValue(d, n, true); }, res.reading);
  } while (false);
  if (client->isConnected()) client->disconnect();
  NimBLEDevice::deleteClient(client);
  return res;
}

}  // namespace bms
