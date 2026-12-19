#pragma once
#include <ctime>
#include <string>
#include "BatteryReading.h"

namespace bms::csv {

constexpr int kCsvCells = 16;

std::string header();
std::string isoTime(const std::tm& local, int utcOffsetMin);  // 2026-12-17T17:05:00-08:00
std::string dailyFileName(const std::tm& local);              // 2026-12-17.csv
// reading == nullptr leaves the value columns empty.
std::string row(const std::string& isoTime, const std::string& name, const std::string& mac,
                const std::string& status, const BatteryReading* reading);

}  // namespace bms::csv
