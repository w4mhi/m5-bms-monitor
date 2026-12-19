#include "CsvFormat.h"
#include <cstdio>

namespace bms::csv {
namespace {

std::string field(const std::string& v) {
  if (v.find_first_of(",\"\n") == std::string::npos) return v;
  std::string out = "\"";
  for (char c : v) {
    if (c == '"') out += '"';
    out += c;
  }
  return out + "\"";
}

std::string num(float v, int decimals) {
  char b[24];
  std::snprintf(b, sizeof b, "%.*f", decimals, static_cast<double>(v));
  return b;
}

std::string num(long v) { return std::to_string(v); }

}  // namespace

std::string header() {
  std::string h =
      "time,battery,mac,status,voltage_v,current_a,power_w,soc_pct,soh_pct,remaining_ah,full_ah,cycles,"
      "t1_c,t2_c,t3_c,t4_c,t_ambient_c,t_mos_c,cell_count,cell_min_v,cell_max_v,cell_spread_mv";
  for (int c = 1; c <= kCsvCells; c++) h += ",cell" + std::to_string(c) + "_v";
  return h + "\n";
}

std::string isoTime(const std::tm& t, int off) {
  char b[64];  // sized for any int field, so GCC sees no truncation
  const char sign = off < 0 ? '-' : '+';
  const int a = off < 0 ? -off : off;
  std::snprintf(b, sizeof b, "%04d-%02d-%02dT%02d:%02d:%02d%c%02d:%02d", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday,
                t.tm_hour, t.tm_min, t.tm_sec, sign, a / 60, a % 60);
  return b;
}

std::string dailyFileName(const std::tm& t) {
  char b[48];  // sized for any int field, so GCC sees no truncation
  std::snprintf(b, sizeof b, "%04d-%02d-%02d.csv", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
  return b;
}

std::string row(const std::string& time, const std::string& name, const std::string& mac, const std::string& status,
                const BatteryReading* r) {
  std::string out = field(time) + "," + field(name) + "," + field(mac) + "," + field(status);
  if (!r) return out + std::string(18 + kCsvCells, ',') + "\n";  // 18 value columns + cells
  out += "," + num(r->voltage_v, 3) + "," + num(r->current_a, 3) + "," + num(r->power_w, 2);
  out += "," + num(r->soc_pct) + "," + num(r->soh_pct);
  out += "," + num(r->remaining_ah, 2) + "," + num(r->full_ah, 2) + "," + num(r->cycles);
  for (int8_t t : r->temps_c) out += "," + num(t);
  out += "," + num(r->cell_count);
  if (r->cell_count) {
    out += "," + num(r->cellMinMv() / 1000.0f, 3) + "," + num(r->cellMaxMv() / 1000.0f, 3) + "," +
           num(r->cellSpreadMv());
  } else {
    out += ",,,";
  }
  for (int c = 0; c < kCsvCells; c++) {
    out += ",";
    if (c < r->cell_count) out += num(r->cells_mv[c] / 1000.0f, 3);
  }
  return out + "\n";
}

}  // namespace bms::csv
