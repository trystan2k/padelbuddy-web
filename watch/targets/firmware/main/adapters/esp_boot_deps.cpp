#include "adapters/esp_boot_deps.h"

#include "bsp/esp-bsp.h"
#include "bsp/touch.h"
#include "esp_log.h"
#include "esp_lvgl_port.h"

namespace padel::firmware {

namespace {

constexpr const char* kTag = "padel-boot";

// The SH8601 panel wants even start and odd end coordinates (same rule as the vendor BSP).
void roundInvalidatedArea(lv_event_t* e) {
  auto* area = static_cast<lv_area_t*>(lv_event_get_param(e));
  area->x1 = (area->x1 >> 1) << 1;
  area->y1 = (area->y1 >> 1) << 1;
  area->x2 = ((area->x2 >> 1) << 1) + 1;
  area->y2 = ((area->y2 >> 1) << 1) + 1;
}

// AXP2101 STATUS1 (vendor XPowersLib `isBatteryConnect()`).
bool batteryPresent(EspPmicReader& pmic) {
  const auto status = pmic.readRegister(kPmicStatus1Reg);
  return status.has_value() && (*status & kPmicStatus1BatteryBit) != 0;
}

}  // namespace

void EspBootDeps::initLogging() {
  esp_log_level_set("*", ESP_LOG_INFO);
  ESP_LOGI(kTag, "padel watch firmware v%s", PADEL_WATCH_VERSION);
}

// BSP pattern (esp32_s3_touch_amoled_2_06.c, bsp_display_start): panel, LVGL port, display.
// The BSP touch indev is not used: touch is read by our router so the controller sees every
// pointer first.
bool EspBootDeps::initDisplay() {
  if (bsp_i2c_init() != ESP_OK) {
    return false;
  }
  hw_.i2c = bsp_i2c_get_handle();

  const bsp_display_config_t panelConfig = {
      .max_transfer_sz = BSP_LCD_H_RES * BSP_LCD_V_RES * BSP_LCD_BITS_PER_PIXEL / 8,
  };
  if (bsp_display_new(&panelConfig, &hw_.panel, &hw_.panelIo) != ESP_OK) {
    return false;
  }
  // The panel is on after bsp_display_new; stay dark until the controller applies the
  // saved brightness.
  if (bsp_display_brightness_set(0) != ESP_OK) {
    return false;
  }

  const lvgl_port_cfg_t portConfig = ESP_LVGL_PORT_INIT_CONFIG();
  if (lvgl_port_init(&portConfig) != ESP_OK) {
    return false;
  }

  lvgl_port_display_cfg_t displayConfig = {};
  displayConfig.io_handle = hw_.panelIo;
  displayConfig.panel_handle = hw_.panel;
  displayConfig.buffer_size = BSP_LCD_H_RES * LVGL_BUFFER_HEIGHT;
  displayConfig.hres = BSP_LCD_H_RES;
  displayConfig.vres = BSP_LCD_V_RES;
  displayConfig.color_format = LV_COLOR_FORMAT_RGB565;
  displayConfig.flags.sw_rotate = true;
  displayConfig.flags.swap_bytes = true;
  // SH8601 is QSPI: the generic path waits for on_color_trans_done before reusing the draw
  // buffer. The RGB path would register vsync callbacks on a non-RGB panel handle (vendor
  // factory example, esp32_s3_touch_amoled_2_06.c bsp_display_lcd_init).
  hw_.display = lvgl_port_add_disp(&displayConfig);
  if (hw_.display == nullptr) {
    return false;
  }
  if (lvgl_port_lock(0)) {
    lv_display_add_event_cb(hw_.display, roundInvalidatedArea, LV_EVENT_INVALIDATE_AREA, nullptr);
    lvgl_port_unlock();
  }
  return true;
}

bool EspBootDeps::initTouch() {
  return bsp_touch_new(nullptr, &hw_.touch) == ESP_OK;
}

// Fails when the PMIC does not answer or reports no battery: both read as unavailable.
bool EspBootDeps::probePmic() {
  return pmic_.attach() && batteryPresent(pmic_);
}

void EspBootDeps::logFault(const char* code) {
  ESP_LOGE(kTag, "fault %s", code);
}

}  // namespace padel::firmware
