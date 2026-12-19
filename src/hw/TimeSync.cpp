#include "TimeSync.h"
#include <M5Unified.h>
#include <esp_sntp.h>
#include <sys/time.h>
#include "core/CsvFormat.h"

namespace bms::timesync {
namespace {

volatile bool g_ntpFresh = false;

void onSync(struct timeval*) { g_ntpFresh = true; }  // lwIP task: no I2C here

int offsetMinutes(const std::tm& local) {
  char buf[8];
  if (std::strftime(buf, sizeof buf, "%z", &local) != 5) return 0;  // "+hhmm"
  const int v = std::atoi(buf + 1);
  const int mins = (v / 100) * 60 + v % 100;
  return buf[0] == '-' ? -mins : mins;
}

}  // namespace

void beginFromRtc(const std::string& tz) {
  M5.Rtc.setSystemTimeFromRtc();
  setenv("TZ", tz.c_str(), 1);
  tzset();
}

void startNtp(const std::string& tz) {
  sntp_set_time_sync_notification_cb(onSync);
  configTzTime(tz.c_str(), "pool.ntp.org", "time.google.com");
}

void loop() {
  if (!g_ntpFresh) return;
  g_ntpFresh = false;
  const time_t now = time(nullptr);
  std::tm utc;
  gmtime_r(&now, &utc);
  M5.Rtc.setDateTime(&utc);
  Serial.printf("clock synced: %s\n", isoNow().c_str());
}

bool clockValid() { return time(nullptr) > 1735689600; }  // after 2025-01-01

std::tm localNow(int* utcOffsetMin) {
  const time_t now = time(nullptr);
  std::tm t;
  localtime_r(&now, &t);
  if (utcOffsetMin) *utcOffsetMin = offsetMinutes(t);
  return t;
}

std::string isoNow() {
  int off = 0;
  const std::tm t = localNow(&off);
  return csv::isoTime(t, off);
}

}  // namespace bms::timesync
