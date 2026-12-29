#include "hw/Board.h"
#include <M5Unified.h>
#include <SD.h>
#include <SPI.h>
#include <esp32-hal-ldo.h>
#include <hal/usb_serial_jtag_ll.h>

// M5GFX copies each smooth-font glyph to the stack before drawing it: about 10 KB for one of the 170 px digits, more
// than the default 8 KB stack holds.
SET_LOOP_TASK_STACK_SIZE(32 * 1024);

namespace bms::board {
namespace {

constexpr int kSdClk = 43, kSdMiso = 39, kSdMosi = 44, kSdCs = 42;

}  // namespace

void begin() {
  Serial.begin(115200);
  // Bytes received while booting stay in the USB FIFO, even across a reset, and block all later input: drop them.
  uint8_t stale[64];
  while (usb_serial_jtag_ll_rxfifo_data_available()) usb_serial_jtag_ll_read_rxfifo(stale, sizeof stale);
  auto cfg = M5.config();
  M5.begin(cfg);  // also powers the ESP32-C6 (WiFi, Bluetooth) through the IO expander
  M5.Display.setRotation(3);
  M5.setTouchButtonHeight(0);  // no touch strip as buttons A, B, C: the screens draw their own controls
}

bool mountSd() {
  // The slot's pins are powered by the P4's LDO_VO4, as in M5Stack's firmware. It stays on.
  static esp_ldo_channel_handle_t power = nullptr;
  if (!power && ldoAcquireChannel(4, 3300, false, &power) != ESP_OK) Serial.println("sd: LDO_VO4 not available");
  SPI.begin(kSdClk, kSdMiso, kSdMosi, kSdCs);
  return SD.begin(kSdCs, SPI, 25000000);
}

// The Tab5 has no USB voltage reading, and sleep on its battery is not ported yet: always "on USB", so the app never
// sleeps or shuts down.
bool readUsb() { return true; }
int readBatteryPct() { return -1; }

void touchFeedback() {
  constexpr uint8_t kChannel = 1;  // its own volume, softer than the alert's channel
  M5.Speaker.setChannelVolume(kChannel, 70);
  M5.Speaker.tone(1800, 10, kChannel);
}

void printPower() {}

}  // namespace bms::board
