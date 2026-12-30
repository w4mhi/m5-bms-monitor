#pragma once
#include <ctime>
#include <string>

namespace bms {
// Appends rows to /bms-monitor/logs/<date>.csv (or unsynced.csv), adding the header to new files.
bool appendCsv(const std::tm& local, bool clockValid, const std::string& rows);

// Serial console, read only: the log files with their sizes, or the content of one (its name, e.g. 2026-12-17.csv).
void listLogs();
void printLog(const std::string& name);
}
