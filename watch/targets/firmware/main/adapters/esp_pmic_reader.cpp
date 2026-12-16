#include "adapters/esp_pmic_reader.h"

#include "sdkconfig.h"

namespace padel::firmware {

namespace {
// AXP2101 7-bit address (vendor XPowersLib AXP2101Constants.h, AXP2101_SLAVE_ADDRESS).
constexpr std::uint16_t kAxp2101Address = 0x34;
constexpr int kProbeTimeoutMs = 100;
constexpr int kReadTimeoutMs = 50;
}  // namespace

bool EspPmicReader::attach() {
  if (hw_.i2c == nullptr) {
    return false;
  }
  if (dev_ != nullptr) {
    return true;
  }
  if (i2c_master_probe(hw_.i2c, kAxp2101Address, kProbeTimeoutMs) != ESP_OK) {
    return false;
  }
  i2c_device_config_t config = {};
  config.dev_addr_length = I2C_ADDR_BIT_LEN_7;
  config.device_address = kAxp2101Address;
  config.scl_speed_hz = CONFIG_BSP_I2C_CLK_SPEED_HZ;
  return i2c_master_bus_add_device(hw_.i2c, &config, &dev_) == ESP_OK;
}

std::optional<std::uint8_t> EspPmicReader::readRegister(std::uint8_t reg) {
  if (dev_ == nullptr) {
    return std::nullopt;
  }
  std::uint8_t value = 0;
  if (i2c_master_transmit_receive(dev_, &reg, 1, &value, 1, kReadTimeoutMs) != ESP_OK) {
    return std::nullopt;
  }
  return value;
}

}  // namespace padel::firmware
