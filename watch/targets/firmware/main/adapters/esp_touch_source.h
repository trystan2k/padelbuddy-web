#pragma once

#include "adapters/esp_hardware.h"
#include "adapters/touch_router.h"

namespace padel::firmware {

// One touch sample from the controller behind the BSP (esp_lcd_touch). No policy.
class EspTouchSource : public TouchSource {
 public:
  explicit EspTouchSource(const EspHardware& hw) : hw_(hw) {}
  TouchRead read() override;

 private:
  const EspHardware& hw_;
};

}  // namespace padel::firmware
