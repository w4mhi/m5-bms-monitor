#pragma once
#include <ctime>
#include <string>

namespace bms {
// Appends rows to /bms-monitor/logs/<date>.csv (or unsynced.csv), adding the header to new files.
bool appendCsv(const std::tm& local, bool clockValid, const std::string& rows);
}
