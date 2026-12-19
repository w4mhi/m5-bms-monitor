#pragma once
#include <ctime>
#include <string>

namespace bms::timesync {
void beginFromRtc(const std::string& tz);  // RTC (UTC) -> system clock, then apply the time zone
void startNtp(const std::string& tz);      // after WiFi connects
void loop();                               // writes a fresh NTP time to the RTC
bool clockValid();                         // false until the clock has been set
std::tm localNow(int* utcOffsetMin = nullptr);
std::string isoNow();
}  // namespace bms::timesync
