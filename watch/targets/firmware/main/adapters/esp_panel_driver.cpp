#include "adapters/esp_panel_driver.h"

#include "bsp/esp-bsp.h"
#include "esp_lcd_panel_ops.h"

namespace padel::firmware {

bool EspPanelDriver::setPanelOn(bool on) {
  return hw_.panel != nullptr && esp_lcd_panel_disp_on_off(hw_.panel, on) == ESP_OK;
}

bool EspPanelDriver::setBrightness(int percent) {
  return bsp_display_brightness_set(percent) == ESP_OK;
}

}  // namespace padel::firmware
