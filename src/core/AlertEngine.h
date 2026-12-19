#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>
#include "BatteryReading.h"
#include "Settings.h"

namespace bms {

enum class AlertKind : uint8_t { SocLow, CellLow, CellHigh, CellSpread, TempHigh, NoReply, Count };
constexpr size_t kAlertKinds = static_cast<size_t>(AlertKind::Count);

const char* alertLabel(AlertKind k);

struct AlertState {
  std::array<bool, kAlertKinds> active{};
  uint8_t missed = 0;

  bool any() const;
  bool isActive(AlertKind k) const { return active[static_cast<size_t>(k)]; }
  AlertKind firstActive() const;  // AlertKind::Count when none
};

// Applies one poll (reading == nullptr: no reply) and returns the alerts that fired.
std::vector<AlertKind> evaluateAlerts(AlertState& state, const AlertLimits& limits, const BatteryReading* reading);

}  // namespace bms
