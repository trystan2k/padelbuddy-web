#pragma once

#include <cstdint>
#include <functional>
#include <optional>

namespace padel::firmware {

// AXP2101 registers read by the monitor (AXP2101 datasheet; same addresses as the vendor
// XPowersLib `isBatteryConnect()` and `getBatteryPercent()`).
inline constexpr std::uint8_t kPmicStatus1Reg = 0x00;      // bit 3: battery present
inline constexpr std::uint8_t kPmicStatus1BatteryBit = 0x08;
inline constexpr std::uint8_t kPmicBatteryPercentReg = 0xA4;  // fuel-gauge percent, 0-100
inline constexpr std::uint32_t kBatteryPollMs = 5000;

// Read-only PMIC access. There is deliberately no write method: the monitor can't change
// a rail, charger or IRQ setting, so vendor/OTP defaults stay.
class PmicReader {
 public:
  virtual ~PmicReader() = default;
  // nullopt on any bus error.
  virtual std::optional<std::uint8_t> readRegister(std::uint8_t reg) = 0;
};

// Polls the fuel gauge and reports changes. Missing battery, a bus error or an out-of-range
// value all give nullopt ("unavailable"), never an invented level.
class BatteryMonitor {
 public:
  using Sink = std::function<void(std::optional<int>)>;

  BatteryMonitor(PmicReader& pmic, Sink sink) : pmic_(pmic), sink_(std::move(sink)) {}

  // Call often; polls on the first call and then every kBatteryPollMs.
  void tick(std::uint64_t nowMs);
  // One read now, reported when it differs from the last report (always the first time).
  void poll();
  std::optional<int> read();

 private:
  PmicReader& pmic_;
  Sink sink_;
  bool reported_ = false;
  std::optional<int> last_;
  bool polled_ = false;
  std::uint64_t lastPollMs_ = 0;
};

}  // namespace padel::firmware
