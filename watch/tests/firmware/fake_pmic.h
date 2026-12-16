#pragma once

#include <map>
#include <optional>
#include <vector>

#include "adapters/battery_monitor.h"

namespace padel::testing {

// PMIC register file. The reader interface has no write method, so `reads` is the whole
// bus traffic the monitor can produce.
class FakePmic : public firmware::PmicReader {
 public:
  std::optional<std::uint8_t> readRegister(std::uint8_t reg) override {
    reads.push_back(reg);
    if (busError) {
      return std::nullopt;
    }
    const auto it = regs.find(reg);
    return it == regs.end() ? std::optional<std::uint8_t>(0) : std::optional<std::uint8_t>(it->second);
  }

  void battery(int percent) {
    regs[firmware::kPmicStatus1Reg] = firmware::kPmicStatus1BatteryBit;
    regs[firmware::kPmicBatteryPercentReg] = static_cast<std::uint8_t>(percent);
  }
  void noBattery() {
    regs[firmware::kPmicStatus1Reg] = 0;
    regs[firmware::kPmicBatteryPercentReg] = 82;  // stale gauge value must be ignored
  }

  std::map<std::uint8_t, std::uint8_t> regs;
  bool busError = false;
  std::vector<std::uint8_t> reads;
};

}  // namespace padel::testing
