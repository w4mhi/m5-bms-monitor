#include "hw/Board.h"
#include <M5Unified.h>
#include <SD.h>
#include <SPI.h>
#include <esp32-hal-hosted.h>
#include <esp32-hal-ldo.h>
#include <esp_attr.h>
#include <esp_lcd_panel_ops.h>
#include <esp_rom_sys.h>
#include <esp_sleep.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <hal/lpwdt_ll.h>
#include <hal/usb_serial_jtag_ll.h>
#include <hal/wdt_hal.h>
#include <lgfx/v1/platforms/esp32p4/Bus_DSI.hpp>
#include <lgfx/v1/platforms/esp32p4/Panel_DSI.hpp>
#include <nimble/nimble_port.h>
#include <soc/rtc.h>
#include <algorithm>
#include "core/PowerSense.h"
#include "core/TapSense.h"

// M5GFX copies each smooth-font glyph to the stack before drawing it: about 10 KB for one of the 170 px digits, more
// than the default 8 KB stack holds.
SET_LOOP_TASK_STACK_SIZE(32 * 1024);

namespace bms::board {
namespace {

constexpr int kSdClk = 43, kSdMiso = 39, kSdMosi = 44, kSdCs = 42;
constexpr int kMinPackMv = 5000;               // less is no battery or a failed read: the pack's protection cuts at 6 V

// Survives resets, so `power` can tell about sleeps on battery after the USB cable is back.
struct SleepNote {
  uint32_t magic;
  uint32_t fresh;     // set on the way out of sleep, cleared by the boot that follows
  uint32_t causes;    // of the last wake: kTimerCause or kTapCause
  int32_t sleepMa;    // battery current while asleep, negative = drain
  int32_t peakMg;     // largest jolt felt in the last sleep
  uint32_t sleeps, timerWakes, tapWakes, freezes;
};
constexpr uint32_t kNoteMagic = 0x7AB5EE03;
constexpr uint32_t kTimerCause = 1, kTapCause = 2;
RTC_NOINIT_ATTR SleepNote g_note;
uint32_t g_wakeCauses = 0;  // why this boot happened; 0 = not a wake

// The display hardware reads its picture from the PSRAM all the time. Left running, it freezes the P4 after some light
// sleeps (measured: at about the 25th; without it 180 of 180 went well). The display is gone until the restart.
void stopDisplay() {
  M5.Display.setBrightness(0);
  M5.Display.sleep();
  delay(120);
  auto* panel = static_cast<lgfx::Panel_DSI*>(M5.Display.getPanel());
  esp_lcd_panel_del(panel->getPanelHandle());
  panel->getBusDSI()->release();
}

// The BMI270 accelerometer records by itself into its FIFO: 100 samples a second, room for 3 s.
constexpr uint8_t kImu = 0x68;
constexpr uint32_t kImuHz = 400000;
constexpr int64_t kNapUs = 500000;

void startRecording() {
  constexpr uint8_t kSetup[][2] = {
      {0x7C, 0x00},  // PWR_CONF: no power save, which would block the FIFO
      {0x7D, 0x04},  // PWR_CTRL: accelerometer only
      {0x40, 0xA8},  // ACC_CONF: 100 Hz
      {0x41, 0x01},  // ACC_RANGE: 4 g
      {0x45, 0x80},  // FIFO_DOWNS: every sample, filtered
      {0x48, 0x00}, {0x49, 0x40},  // FIFO_CONFIG: accelerometer data without headers
      {0x7E, 0xB0},  // CMD: empty the FIFO
  };
  for (const auto& r : kSetup) {
    M5.In_I2C.writeRegister8(kImu, r[0], r[1], kImuHz);
    delay(2);
  }
}

bool readTap(TapSense& tap) {
  constexpr int kSample = 6;
  static uint8_t buf[170 * kSample];
  uint8_t n[2] = {};
  if (!M5.In_I2C.readRegister(kImu, 0x24, n, 2, kImuHz)) return false;
  const int len = std::min<int>(n[0] | (n[1] & 0x3F) << 8, sizeof buf) / kSample * kSample;
  if (len == 0 || !M5.In_I2C.readRegister(kImu, 0x26, buf, len, kImuHz)) return false;
  bool tapped = false;
  for (const uint8_t* p = buf; p < buf + len; p += kSample) {
    const auto mg = [p](int axis) { return static_cast<int16_t>(p[axis * 2] | p[axis * 2 + 1] << 8) / 8.192f; };
    if (tap.feed(mg(0), mg(1), mg(2))) tapped = true;
  }
  return tapped;
}

// Restarts the P4 if a nap freezes it: without it only the power button would help. The bootloader takes it over.
wdt_hal_context_t g_watchdog;
void startWatchdog() {
  constexpr uint32_t kSeconds = 6;
  wdt_hal_init(&g_watchdog, WDT_RWDT, 0, false);
  wdt_hal_write_protect_disable(&g_watchdog);
  wdt_hal_config_stage(&g_watchdog, WDT_STAGE0, kSeconds * rtc_clk_slow_freq_get_hz(), WDT_STAGE_ACTION_RESET_RTC);
  lpwdt_ll_set_pause_in_sleep_en(&LP_WDT, false);
  wdt_hal_enable(&g_watchdog);
  wdt_hal_feed(&g_watchdog);
}

bool readBatteryMa(int& ma) {
  float a = 0;
  if (!M5.Power.Ina226.readShuntCurrent(&a)) return false;
  ma = static_cast<int>(a * -1000.0f);  // the shunt reads charging as negative
  return true;
}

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
  if (g_note.magic != kNoteMagic) g_note = SleepNote{.magic = kNoteMagic};
  if (g_note.fresh && esp_reset_reason() == ESP_RST_WDT) g_note.freezes++;
  if (g_note.fresh) g_wakeCauses = g_note.causes;
  g_note.fresh = 0;
  delay(40);  // the battery monitor's first average takes 35 ms, and the first reading decides USB or battery
}

bool mountSd() {
  // The slot's pins are powered by the P4's LDO_VO4, as in M5Stack's firmware. It stays on.
  static esp_ldo_channel_handle_t power = nullptr;
  if (!power && ldoAcquireChannel(4, 3300, false, &power) != ESP_OK) Serial.println("sd: LDO_VO4 not available");
  SPI.begin(kSdClk, kSdMiso, kSdMosi, kSdCs);
  return SD.begin(kSdCs, SPI, 25000000);
}

// The Tab5 has no USB voltage reading: the battery's current tells (core/PowerSense.h).
bool readUsb() {
  static UsbSense sense;
  int ma = 0;
  if (!readBatteryMa(ma)) return sense.onUsb();
  return sense.step(ma, HWCDC::isPlugged());
}

int readBatteryPct() {
  const int mv = M5.Power.getBatteryVoltage();  // the whole pack: two cells in series
  return mv < kMinPackMv ? -1 : cellLevelPct(mv / 2);
}

WakeReason wakeReason() {
  if (g_wakeCauses == kTapCause) return WakeReason::Touch;
  if (g_wakeCauses == kTimerCause) return WakeReason::Timer;
  return WakeReason::ColdBoot;
}

// At M5GFX's 44.1 kHz the backlight hardly gets darker however low the level (tried down to 0.4 %). At 200 Hz it does.
void setBacklight(int brightnessPct, bool dimmed) {
  constexpr uint8_t kPin = 22, kBits = 9;  // as in M5GFX, which keeps setting the level
  constexpr uint32_t kNormalHz = 44100, kDimHz = 200;
  static bool slow = false;
  if (dimmed != slow) {
    if (ledcChangeFrequency(kPin, dimmed ? kDimHz : kNormalHz, kBits) == 0) Serial.println("backlight: frequency not set");
    else slow = dimmed;
  }
  const int pct = dimmed ? std::max(3, brightnessPct / 12) : brightnessPct;
  M5.Display.setBrightness(static_cast<uint8_t>(pct * 255 / 100));
}

// Not Display.sleep(): the panel and the touch are one chip (ST7123), and asleep it stops scanning.
void screenOff() { M5.Display.setBrightness(0); }

// A tap cannot wake the chip by itself: the touch scans only while the P4 sends a picture, and the accelerometer's
// interrupt does not reach the P4. So the accelerometer records on its own, and the P4 wakes twice a second for about
// 7 ms to look for a tap in it. Ended by a restart: to the app it is the same as the Core2's deep sleep.
void sleepFor(uint32_t seconds, int tapMg) {
  const int64_t end = esp_timer_get_time() + seconds * 1000000LL;
  // The C6 is switched off below. Its driver restarts the P4 when the C6 vanishes, so end the link first. (Not
  // BLEDevice::deinit: that deletes the last BLE client, which pollBattery has already deleted.)
  if (hostedIsBLEActive()) {
    nimble_port_stop();
    hostedDeinitBLE();
  }
  M5.Speaker.end();
  stopDisplay();
  M5.getIOExpander(0).digitalWrite(1, false);  // speaker amplifier
  M5.getIOExpander(0).digitalWrite(2, false);  // 5 V on the expansion ports
  M5.getIOExpander(1).digitalWrite(3, false);  // 5 V on the USB-A port
  M5.getIOExpander(1).digitalWrite(0, false);  // ESP32-C6; the restart powers it again (M5.begin)
  startRecording();

  g_note.sleeps++;
  g_note.causes = kTimerCause;
  g_note.fresh = 1;  // set now: a freeze that ends in the watchdog's reset then passes for a timer wake
  startWatchdog();
  TapSense tap(tapMg);
  bool tapped = false;
  int ma = 0;
  while (!tapped) {
    const int64_t left = end - esp_timer_get_time();
    if (left <= 0) break;
    esp_sleep_enable_timer_wakeup(std::min<int64_t>(left, kNapUs));
    esp_light_sleep_start();
    wdt_hal_feed(&g_watchdog);
    if (readBatteryMa(ma)) g_note.sleepMa = ma;  // the monitor's average from the nap
    tapped = readTap(tap);
  }
  g_note.peakMg = tap.peakMg();
  if (tapped) {
    g_note.causes = kTapCause;
    g_note.tapWakes++;
  } else {
    g_note.timerWakes++;
  }
  wdt_hal_feed(&g_watchdog);
  esp_rom_software_reset_system();  // not esp_restart(): its handlers would talk to the C6, which is off
}

void touchFeedback() {
  constexpr uint8_t kChannel = 1;  // its own volume, softer than the alert's channel
  M5.Speaker.setChannelVolume(kChannel, 70);
  M5.Speaker.tone(1800, 10, kChannel);
}

void printPower() {
  int ma = 0;
  const bool ok = readBatteryMa(ma);
  Serial.printf("ina226 %s  %d mA  usb host %d\n", ok ? "ok" : "FAILED", ma, HWCDC::isPlugged());
  Serial.printf("sleeps %lu  timer wakes %lu  tap wakes %lu  freezes %lu  last: %s, jolt %ld mg, %ld mA while asleep\n",
                static_cast<unsigned long>(g_note.sleeps), static_cast<unsigned long>(g_note.timerWakes),
                static_cast<unsigned long>(g_note.tapWakes), static_cast<unsigned long>(g_note.freezes),
                g_note.causes == kTapCause ? "tap" : g_note.causes == kTimerCause ? "timer" : "none",
                static_cast<long>(g_note.peakMg), static_cast<long>(g_note.sleepMa));
}

}  // namespace bms::board
