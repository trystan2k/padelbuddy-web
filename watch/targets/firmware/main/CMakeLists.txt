# Composition root and the thin ESP glue. Policy lives in the portable adapters (compiled
# by the host tests too); the esp_*.cpp files only call drivers.
idf_component_register(
  SRCS
    app_main.cpp
    adapters/battery_monitor.cpp
    adapters/ble_hid_transport.cpp
    adapters/boot_sequence.cpp
    adapters/nvs_settings_store.cpp
    adapters/panel_power.cpp
    adapters/peer_id.cpp
    adapters/settings_codec.cpp
    adapters/touch_router.cpp
    adapters/esp_ble_hid_driver.cpp
    adapters/esp_boot_deps.cpp
    adapters/esp_kv_store.cpp
    adapters/esp_panel_driver.cpp
    adapters/esp_pmic_reader.cpp
    adapters/esp_touch_source.cpp
  INCLUDE_DIRS "."
  REQUIRES padel_shared
  PRIV_REQUIRES
    waveshare__esp32_s3_touch_amoled_2_06
    espressif__esp_lvgl_port
    espressif__esp_lcd_touch
    esp_lcd esp_driver_i2c esp_timer nvs_flash esp_psram heap bt esp_hid)

target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Werror)
