// Tab5 BLE test. Serial commands:
//   scan               list BLE devices (batteries marked *)
//   read               read every battery found by the last scan
//   read <mac> [type]  read one battery (type 0 = public, 1 = random)
//   wifi               start the WiFi radio and list networks
//   wifi <ssid>|<pass> join a network (not stored)
//   wifi off           stop WiFi
//   loop <n>           scan once, then read the batteries n times
//   c6update           flash the C6 with the image stored in the spiffs partition (see kC6Size, kC6Sha)
//   info               firmware versions, WiFi state, free memory
#include <Arduino.h>
#include <BLEDevice.h>
#include <M5Unified.h>
#include <WiFi.h>
#include <esp32-hal-hosted.h>
#include <esp_partition.h>
#include <esp_timer.h>
#include <host/ble_gap.h>
#include <hal/usb_serial_jtag_ll.h>
#include <mbedtls/sha256.h>
#include <mutex>
#include <string>
#include <vector>
#include "core/EcoWorthyProtocol.h"

using namespace bms;

struct Found {
  std::string mac;
  uint8_t type;
};
static std::vector<Found> batteries;
static std::mutex rxMutex;  // notifications arrive on the BLE host task
static proto::FrameAssembler assembler;

static void say(const char* f, ...) {
  char b[256];
  va_list ap;
  va_start(ap, f);
  vsnprintf(b, sizeof b, f, ap);
  va_end(ap);
  Serial.println(b);
  M5.Display.println(b);
}

static void onNotify(BLERemoteCharacteristic*, uint8_t* data, size_t len, bool) {
  std::lock_guard<std::mutex> lock(rxMutex);
  assembler.feed(data, len);
}

static bool exchange(BLERemoteCharacteristic* tx, uint8_t cmd, proto::Frame& out) {
  {
    std::lock_guard<std::mutex> lock(rxMutex);
    assembler.reset();
  }
  auto req = proto::buildRequest(cmd);
  if (!tx->writeValue(req.data(), req.size(), true)) return false;
  const uint32_t start = millis();
  while (millis() - start < 3000) {
    {
      std::lock_guard<std::mutex> lock(rxMutex);
      if (assembler.complete()) {
        if (assembler.result(out) != proto::ParseStatus::Ok) return false;
        if (out.cmd == cmd) return true;
        assembler.reset();
      }
    }
    delay(20);
  }
  return false;
}

static void scan() {
  BLEScan* s = BLEDevice::getScan();
  s->setActiveScan(true);
  s->setInterval(100);
  s->setWindow(99);
  BLEScanResults* r = s->start(8, false);
  batteries.clear();
  const int n = r ? r->getCount() : -1;
  say("SCAN %d devices", n);
  for (int i = 0; i < n; i++) {
    BLEAdvertisedDevice d = r->getDevice(i);
    const bool eco =
        proto::looksLikeEcoWorthy(d.getName().c_str(), d.isAdvertisingService(BLEUUID(proto::kServiceUuid)));
    const std::string mac = d.getAddress().toString().c_str();
    if (eco) {
      batteries.push_back({mac, d.getAddressType()});
      say(" * %s type %d rssi %d %s", mac.c_str(), d.getAddressType(), d.getRSSI(), d.getName().c_str());
    }
  }
  s->clearResults();
  say("SCAN batteries: %d", static_cast<int>(batteries.size()));
}

// BLEClient::connect ignores its timeout argument on NimBLE. It also misses a link that drops before its CONNECT
// event (handleGAPEvent returns early on the unknown handle) and then waits 31 s, with nothing left to cancel.
struct Pending {
  TaskHandle_t task;
  ble_addr_t addr;
  volatile bool done;             // the timer callback has finished
  volatile int linkUp, cancelRc;  // what the timer found; linkUp -1 = it did not fire
};
static Pending pending;

static void onConnectTimer(void*) {
  ble_gap_conn_desc d;
  pending.linkUp = ble_gap_conn_find_by_addr(&pending.addr, &d) == 0;
  pending.cancelRc = pending.linkUp ? ble_gap_terminate(d.conn_handle, BLE_ERR_REM_USER_CONN_TERM) : ble_gap_conn_cancel();
  vTaskDelay(pdMS_TO_TICKS(500));                    // normally the library's own event ends the wait
  xTaskNotify(pending.task, 1UL << 31, eSetBits);  // BLEUtils' TASK_BLOCK_BIT: ends it when no event came
  pending.done = true;
}

static bool connectFor(BLEClient* c, const Found& b, uint32_t ms) {
  static esp_timer_handle_t timer = nullptr;
  if (!timer) {
    esp_timer_create_args_t a = {};
    a.callback = onConnectTimer;
    a.name = "conn";
    esp_timer_create(&a, &timer);
  }
  BLEAddress addr(String(b.mac.c_str()), b.type);
  pending.task = xTaskGetCurrentTaskHandle();
  pending.addr.type = b.type;
  memcpy(pending.addr.val, addr.getNative(), 6);
  pending.linkUp = -1;
  pending.done = false;
  const uint32_t t0 = millis();
  esp_timer_start_once(timer, ms * 1000ULL);
  bool ok = c->connect(addr, b.type);
  if (esp_timer_stop(timer) != ESP_OK) {  // it fired: a forced release looks like success to the library
    while (!pending.done) delay(10);
    ulTaskNotifyValueClear(nullptr, 1UL << 31);  // must not end the next wait
    xTaskNotifyStateClear(nullptr);
    ok = false;
  }
  if (!ok || pending.linkUp >= 0)
    say("STALL %s connect %s after %lu ms, link up %d, cancel rc %d", b.mac.c_str(), ok ? "ok" : "failed", millis() - t0,
        pending.linkUp, pending.cancelRc);
  return ok;
}

static int connectTries = 0;

static const char* attempt(BLEClient*& c, const Found& b, BatteryReading& r) {
  for (connectTries = 1; !connectFor(c, b, 5000); connectTries++) {
    delete c;  // its state is unknown after a failed attempt
    c = BLEDevice::createClient();
    if (connectTries == 3) return "connect failed";
    delay(300);
  }
  BLERemoteService* svc = c->getService(BLEUUID(proto::kServiceUuid));
  if (!svc) return "no service";
  BLERemoteCharacteristic* tx = svc->getCharacteristic(BLEUUID(proto::kWriteUuid));
  BLERemoteCharacteristic* rx = svc->getCharacteristic(BLEUUID(proto::kNotifyUuid));
  if (!tx || !rx) return "no characteristic";
  if (!rx->subscribe(true, onNotify)) return "subscribe failed";
  delay(200);
  proto::Frame f;
  exchange(tx, proto::kCmdHandshake, f);  // a missing echo is harmless
  if (!exchange(tx, proto::kCmdInfo, f) || !proto::decodeInfo(f.payload, r)) return "no info reply";
  if (!exchange(tx, proto::kCmdCells, f) || !proto::decodeCells(f.payload, r)) return "no cells reply";
  return nullptr;
}

static bool readBattery(const Found& b) {
  const uint32_t t0 = millis();
  BLEClient* c = BLEDevice::createClient();
  BatteryReading r;
  const char* err = attempt(c, b, r);
  if (c->isConnected()) {
    c->disconnect();
    for (int i = 0; i < 100 && c->isConnected(); i++) delay(20);
  }
  delete c;
  if (err) {
    say("READ %s FAILED: %s (%lu ms)", b.mac.c_str(), err, millis() - t0);
    return false;
  }
  say("READ %s OK %.2f V %.2f A %d%% %d cells %u-%u mV max %d C (%lu ms, try %d)", b.mac.c_str(), r.voltage_v, r.current_a,
      r.soc_pct, r.cell_count, r.cellMinMv(), r.cellMaxMv(), r.maxTempC(), millis() - t0, connectTries);
  return true;
}

static void info() {
  uint32_t a = 0, b = 0, c = 0, d = 0, e = 0, f = 0;
  hostedGetHostVersion(&a, &b, &c);
  hostedGetSlaveVersion(&d, &e, &f);
  say("INFO hosted: P4 %lu.%lu.%lu, C6 %lu.%lu.%lu, update suggested: %s", a, b, c, d, e, f,
      hostedHasUpdate() ? "yes" : "no");
  say("INFO wifi status %d rssi %d, free heap %lu", WiFi.status(), WiFi.RSSI(), ESP.getFreeHeap());
}

static void wifi(const std::string& arg) {
  if (arg == "off") {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    say("WIFI off");
    return;
  }
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  if (arg.empty()) {
    say("WIFI scan: %d networks", WiFi.scanNetworks());
    WiFi.scanDelete();
    return;
  }
  const size_t bar = arg.find('|');
  WiFi.begin(arg.substr(0, bar).c_str(), bar == std::string::npos ? "" : arg.substr(bar + 1).c_str());
  for (int i = 0; i < 150 && WiFi.status() != WL_CONNECTED; i++) delay(100);
  say("WIFI %s", WiFi.status() == WL_CONNECTED ? "joined" : "join FAILED");
}

// https://espressif.github.io/arduino-esp32/hosted/esp32c6-v2.13.1.bin, written to 0x290000 with esptool.
constexpr size_t kC6Size = 1244160;
constexpr const char* kC6Sha = "2d8a98801680f1feccdc8c20ace05617c425d4f8f5041fd5b17cb8dc802c643f";

static void c6update() {
  const esp_partition_t* part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, nullptr);
  if (!part || part->size < kC6Size) return say("C6 no partition");
  static uint8_t buf[1024];
  uint8_t sum[32];
  mbedtls_sha256_context sha;
  mbedtls_sha256_init(&sha);
  mbedtls_sha256_starts(&sha, 0);
  for (size_t at = 0; at < kC6Size; at += sizeof buf) {
    const size_t n = std::min(sizeof buf, kC6Size - at);
    if (esp_partition_read(part, at, buf, n) != ESP_OK) return say("C6 read error, nothing sent");
    mbedtls_sha256_update(&sha, buf, n);
  }
  mbedtls_sha256_finish(&sha, sum);
  mbedtls_sha256_free(&sha);
  char hex[65];
  for (int i = 0; i < 32; i++) snprintf(hex + i * 2, 3, "%02x", sum[i]);
  if (strcmp(hex, kC6Sha) != 0) return say("C6 image hash MISMATCH, nothing sent");
  say("C6 image hash ok, sending");
  if (!hostedBeginUpdate()) return say("C6 begin FAILED");
  for (size_t at = 0; at < kC6Size; at += sizeof buf) {
    const size_t n = std::min(sizeof buf, kC6Size - at);
    if (esp_partition_read(part, at, buf, n) != ESP_OK || !hostedWriteUpdate(buf, n)) return say("C6 write FAILED at %u", at);
    if (at % (128 * 1024) == 0) say("C6 sent %u KB", at / 1024);
  }
  if (!hostedEndUpdate()) return say("C6 end FAILED, not activated");
  say("C6 image accepted; activate %s", hostedActivateUpdate() ? "ok" : "FAILED");
}

static void run(const std::string& line) {
  const size_t sp = line.find(' ');
  const std::string cmd = line.substr(0, sp), arg = sp == std::string::npos ? "" : line.substr(sp + 1);
  if (cmd == "scan") scan();
  else if (cmd == "info") info();
  else if (cmd == "c6update") c6update();
  else if (cmd == "wifi") wifi(arg);
  else if (cmd == "read" && arg.empty()) for (auto& b : batteries) readBattery(b);
  else if (cmd == "read") readBattery({arg.substr(0, 17), static_cast<uint8_t>(arg.size() > 18 ? arg[18] - '0' : 0)});
  else if (cmd == "loop") {
    scan();
    int ok = 0, total = 0;
    for (int i = 0; i < atoi(arg.c_str()); i++)
      for (auto& b : batteries) { total++; ok += readBattery(b); }
    say("LOOP %d of %d reads ok", ok, total);
  } else say("commands: scan, read, wifi, loop <n>, info");
  Serial.println("DONE");
}

void setup() {
  Serial.begin(115200);
  // Bytes received during boot survive a reset in the USB FIFO and block all later input: drop them.
  uint8_t stale[64];
  while (usb_serial_jtag_ll_rxfifo_data_available()) usb_serial_jtag_ll_read_rxfifo(stale, sizeof stale);
  M5.begin();  // also powers the C6 through the IO expander
  M5.Display.setRotation(3);
  M5.Display.setTextSize(3);
  M5.Display.setTextScroll(true);
  delay(1500);
  const bool ok = BLEDevice::init("BMS-Tab5-Test");
  say("BOOT ble init %s, hosted %s", ok ? "ok" : "FAILED", BLEDevice::isHostedBLE() ? "yes" : "no");
  Serial.println("DONE");
}

void loop() {
  static std::string line;
  while (Serial.available()) {
    const char ch = Serial.read();
    if (ch == '\n' || ch == '\r') {
      if (!line.empty()) run(line);
      line.clear();
    } else line += ch;
  }
  delay(10);
}
