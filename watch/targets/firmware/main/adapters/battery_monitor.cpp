#include "adapters/battery_monitor.h"

namespace padel::firmware {

std::optional<int> BatteryMonitor::read() {
  const auto status = pmic_.readRegister(kPmicStatus1Reg);
  if (!status || (*status & kPmicStatus1BatteryBit) == 0) {
    return std::nullopt;
  }
  const auto percent = pmic_.readRegister(kPmicBatteryPercentReg);
  if (!percent || *percent > 100) {
    return std::nullopt;
  }
  return static_cast<int>(*percent);
}

void BatteryMonitor::poll() {
  const std::optional<int> now = read();
  if (reported_ && now == last_) {
    return;
  }
  reported_ = true;
  last_ = now;
  if (sink_) {
    sink_(now);
  }
}

void BatteryMonitor::tick(std::uint64_t nowMs) {
  if (polled_ && nowMs - lastPollMs_ < kBatteryPollMs) {
    return;
  }
  polled_ = true;
  lastPollMs_ = nowMs;
  poll();
}

}  // namespace padel::firmware
