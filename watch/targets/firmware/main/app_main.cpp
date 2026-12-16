// Composition root. Mirrors the simulator's SimApp: one task owns the controller, the UI
// host and every LVGL call. Touch samples, battery polls and ticks are polled here, under
// the LVGL port lock; nothing else touches the controller.
#include <memory>
#include <string>

#include "adapters/battery_monitor.h"
#include "adapters/ble_hid_transport.h"
#include "adapters/boot_sequence.h"
#include "adapters/driver_bond_store.h"
#include "adapters/esp_boot_deps.h"
#include "adapters/esp_ble_hid_driver.h"
#include "adapters/esp_clock.h"
#include "adapters/esp_hardware.h"
#include "adapters/esp_kv_store.h"
#include "adapters/esp_panel_driver.h"
#include "adapters/esp_pmic_reader.h"
#include "adapters/esp_touch_source.h"
#include "adapters/fault_codes.h"
#include "adapters/nvs_settings_store.h"
#include "adapters/panel_power.h"
#include "adapters/touch_router.h"
#include "application/remote_controller.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_lvgl_port.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "ui/screens/ui_host.h"

namespace {

constexpr const char* kTag = "padel";
constexpr const char* kSettingsPartition = "padelcfg";  // partitions.csv
constexpr TickType_t kLoopTicks = pdMS_TO_TICKS(10);
constexpr std::uint64_t kStatsPeriodMs = 60000;

// NFR-12 instrumentation: the measured numbers come from the lab, not from this log.
void logResources() {
  ESP_LOGI(kTag, "heap internal free=%u min=%u psram free=%u main stack high-water=%u bytes",
           static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
           static_cast<unsigned>(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL)),
           static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)),
           static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));
}

}  // namespace

extern "C" void app_main(void) {
  using namespace padel;
  using namespace padel::firmware;

  EspHardware hw;
  EspClock clock;
  auto kv = makeEspKvStore(kSettingsPartition);
  NvsSettingsStore settings(*kv);
  EspBleHidDriver bleDriver;
  DriverBondStore bonds(bleDriver);
  EspPanelDriver panelDriver(hw);
  EspPmicReader pmic(hw);
  EspTouchSource touchSource(hw);

  application::RemoteController* controllerPtr = nullptr;
  std::unique_ptr<ui::UiHost> ui;

  // Stack callbacks only post to a queue; this task drains it and is the only one that reaches
  // the controller. The trace is stage and report bytes only: no address, key or passkey.
  BleHidTransport transport(
      bleDriver, clock,
      [&controllerPtr](const ports::TransportEvent& event) {
        if (controllerPtr != nullptr) {
          controllerPtr->onTransport(event);
        }
      },
      [](const std::string& line) { ESP_LOGI(kTag, "%s", line.c_str()); });
  // A failed panel call must never leave an armed watch with a dark or unknown panel: latch it.
  PanelPower power(panelDriver, [&controllerPtr](const char* code) {
    ESP_LOGE(kTag, "fault %s", code);
    if (controllerPtr != nullptr) {
      controllerPtr->hardwareFault(code);
    }
  });

  application::RemoteController controller(clock, transport, bonds, settings, power,
                                           application::RemoteControllerConfig::fromDesignTokens());
  controllerPtr = &controller;

  BatteryMonitor battery(pmic, [&controller](std::optional<int> percent) { controller.onBattery(percent); });
  TouchRouter router([&ui](application::PointerEvent::Kind kind, int id, int x, int y) {
    if (ui) {
      ui->pointer(kind, id, x, y);
    }
  });

  EspBootDeps deps(hw, settings, pmic, [&] {
    if (lvgl_port_lock(0)) {
      ui = std::make_unique<ui::UiHost>(hw.display, controller, ui::ViewContext{});
      // Retry on the startup-failure screen is a clean, disarmed restart.
      ui->setRetryInit([] { esp_restart(); });
      lvgl_port_unlock();
    }
  });

  const BootReport report = BootSequence::run(deps, controller, transport);
  logResources();

  if (report.outcome == BootReport::Outcome::NoUi) {
    // No UI is possible: never armed, no transport. Stay alive for serial recovery.
    ESP_LOGE(kTag, "%s: no display, idle", fault::kDisplayInit);
    for (;;) {
      vTaskDelay(pdMS_TO_TICKS(1000));
    }
  }

  std::uint64_t nextStatsMs = clock.nowMs() + kStatsPeriodMs;
  for (;;) {
    const std::uint64_t now = clock.nowMs();
    if (ui && lvgl_port_lock(0)) {
      router.poll(touchSource);
      bleDriver.poll([&transport](const DriverEvent& event) { transport.onDriverEvent(event); });
      transport.tick();
      controller.tick();
      battery.tick(now);
      ui->refresh(now);
      lvgl_port_unlock();
    }
    if (now >= nextStatsMs) {
      logResources();
      nextStatsMs = now + kStatsPeriodMs;
    }
    vTaskDelay(kLoopTicks);
  }
}
