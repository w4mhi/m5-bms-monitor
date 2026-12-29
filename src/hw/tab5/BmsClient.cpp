#include "hw/BmsClient.h"
#include <Arduino.h>
#include <BLEDevice.h>
#include <esp_timer.h>
#include <host/ble_gap.h>
#include "hw/BmsExchange.h"

namespace bms {
namespace {

constexpr uint32_t kConnectBudgetMs = 15000;   // all attempts of one poll
constexpr uint32_t kAttemptMs = 6000;          // one attempt; a good one takes 0.5 to 3 s
constexpr uint32_t kWatchMs = 100;
constexpr int kGoneChecks = 5;                 // no link and no attempt for this many checks: connect() is stuck
constexpr uint32_t kReleaseBit = 1UL << 31;    // BLEUtils' TASK_BLOCK_BIT, which ends connect()'s wait

BmsExchange g_exchange;

void onNotify(BLERemoteCharacteristic*, uint8_t* data, size_t len, bool) { g_exchange.feed(data, len); }

// BLEClient::connect (Arduino core 3.3.13) ignores its timeout argument, and it misses a link that drops before the
// CONNECT event: handleGAPEvent ignores the DISCONNECT of a handle it does not know yet. It then waits 31 s although
// nothing is left to wait for (measured: about 1 in 10 connects to a weak battery). The watch ends such a wait.
struct Watch {
  std::mutex mutex;
  bool active = false;    // connect() is running
  bool released = false;  // the watch ended it: its result means nothing
  TaskHandle_t task = nullptr;
  ble_addr_t addr{};
  uint32_t startMs = 0;
  bool ended = false;  // over time: the attempt or link was cancelled, once
  int gone = 0;
};
Watch g_watch;

void onWatch(void*) {
  std::lock_guard<std::mutex> lock(g_watch.mutex);
  Watch& w = g_watch;
  if (!w.active || w.released) return;
  ble_gap_conn_desc desc;
  const bool linked = ble_gap_conn_find_by_addr(&w.addr, &desc) == 0;
  const bool trying = ble_gap_conn_active() != 0;
  if (!w.ended && (linked || trying) && millis() - w.startMs > kAttemptMs) {
    w.ended = true;
    if (linked) ble_gap_terminate(desc.conn_handle, BLE_ERR_REM_USER_CONN_TERM);
    else ble_gap_conn_cancel();
  }
  w.gone = linked || trying ? 0 : w.gone + 1;
  if (w.gone < kGoneChecks && millis() - w.startMs < kAttemptMs + 2000) return;
  w.released = true;
  xTaskNotify(w.task, kReleaseBit, eSetBits);
}

bool connectOnce(BLEClient* client, const BatteryEntry& b) {
  static esp_timer_handle_t timer = nullptr;
  if (!timer) {
    esp_timer_create_args_t args = {};
    args.callback = onWatch;
    args.name = "ble-watch";
    if (esp_timer_create(&args, &timer) != ESP_OK) return false;
  }
  BLEAddress addr(String(b.mac.c_str()), b.addr_type);
  {
    std::lock_guard<std::mutex> lock(g_watch.mutex);
    g_watch.active = true;
    g_watch.released = g_watch.ended = false;
    g_watch.gone = 0;
    g_watch.task = xTaskGetCurrentTaskHandle();
    g_watch.addr.type = b.addr_type;
    memcpy(g_watch.addr.val, addr.getNative(), sizeof g_watch.addr.val);
    g_watch.startMs = millis();
  }
  esp_timer_start_periodic(timer, kWatchMs * 1000ULL);
  const bool ok = client->connect(addr, b.addr_type);
  esp_timer_stop(timer);
  std::lock_guard<std::mutex> lock(g_watch.mutex);  // after this the watch cannot notify any more
  g_watch.active = false;
  if (!g_watch.released) return ok;
  ulTaskNotifyValueClear(nullptr, kReleaseBit);  // must not end the next wait
  xTaskNotifyStateClear(nullptr);
  return false;
}

// A connected client, or nullptr. A failed attempt leaves a client in an unknown state: each one gets its own.
BLEClient* connectBattery(const BatteryEntry& b) {
  const uint32_t start = millis();
  for (int attempt = 1;; attempt++) {
    BLEClient* client = BLEDevice::createClient();
    if (!client) return nullptr;
    const uint32_t t0 = millis();
    if (connectOnce(client, b)) return client;
    delete client;
    Serial.printf("ble: %s connect attempt %d failed after %lu ms\n", b.mac.c_str(), attempt,
                  static_cast<unsigned long>(millis() - t0));
    if (millis() - start > kConnectBudgetMs) return nullptr;
    delay(300);
  }
}

}  // namespace

void beginBluetooth() {
  if (!BLEDevice::init("BMS-Monitor")) Serial.println("ble: init FAILED (ESP32-C6 not answering)");
}

PollResult pollBattery(const BatteryEntry& b) {
  PollResult res;
  BLEClient* client = connectBattery(b);
  if (!client) {
    res.error = PollError::ConnectFailed;
    return res;
  }
  do {
    res.rssi = static_cast<int8_t>(client->getRssi());
    BLERemoteService* svc = client->getService(BLEUUID(proto::kServiceUuid));
    BLERemoteCharacteristic* tx = svc ? svc->getCharacteristic(BLEUUID(proto::kWriteUuid)) : nullptr;
    BLERemoteCharacteristic* rx = svc ? svc->getCharacteristic(BLEUUID(proto::kNotifyUuid)) : nullptr;
    if (!tx || !rx || !rx->subscribe(true, onNotify)) {
      res.error = PollError::NoService;
      break;
    }
    delay(200);
    res.error = g_exchange.run(
        [tx](const uint8_t* d, size_t n) { return tx->writeValue(const_cast<uint8_t*>(d), n, true); }, res.reading);
  } while (false);
  if (client->isConnected()) {
    client->disconnect();
    for (const uint32_t t0 = millis(); client->isConnected() && millis() - t0 < 2000;) delay(10);
  }
  delete client;
  return res;
}

}  // namespace bms
