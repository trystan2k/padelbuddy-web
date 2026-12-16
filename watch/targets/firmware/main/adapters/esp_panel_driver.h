#pragma once

#include "adapters/esp_hardware.h"
#include "adapters/panel_power.h"

namespace padel::firmware {

// Panel on/off and brightness through the BSP and esp_lcd. No policy.
class EspPanelDriver : public PanelDriver {
 public:
  explicit EspPanelDriver(const EspHardware& hw) : hw_(hw) {}
  bool setPanelOn(bool on) override;
  bool setBrightness(int percent) override;

 private:
  const EspHardware& hw_;
};

}  // namespace padel::firmware
