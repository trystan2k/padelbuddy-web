#pragma once

#include "driver/i2c_master.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_touch.h"
#include "lvgl.h"

namespace padel::firmware {

// Handles shared by the ESP glue. Filled by EspBootDeps; null until its step has run.
struct EspHardware {
  i2c_master_bus_handle_t i2c = nullptr;
  esp_lcd_panel_handle_t panel = nullptr;
  esp_lcd_panel_io_handle_t panelIo = nullptr;
  esp_lcd_touch_handle_t touch = nullptr;
  lv_display_t* display = nullptr;
};

}  // namespace padel::firmware
