#pragma once

#include "adapters/battery_monitor.h"
#include "adapters/esp_hardware.h"

namespace padel::firmware {

// AXP2101 register reads over the BSP's I2C bus. Read-only: the device is addressed and a
// register is read; nothing is ever written to a PMIC register.
class EspPmicReader : public PmicReader {
 public:
  explicit EspPmicReader(const EspHardware& hw) : hw_(hw) {}
  // Adds the device to the bus. false when the bus is missing or the device is absent.
  bool attach();
  std::optional<std::uint8_t> readRegister(std::uint8_t reg) override;

 private:
  const EspHardware& hw_;
  i2c_master_dev_handle_t dev_ = nullptr;
};

}  // namespace padel::firmware
