#pragma once

#include <functional>

#include "adapters/boot_sequence.h"
#include "adapters/esp_hardware.h"
#include "adapters/esp_pmic_reader.h"
#include "adapters/nvs_settings_store.h"

namespace padel::firmware {

// Init steps over the BSP, in the order BootSequence calls them. No policy: failures are
// reported as return values and BootSequence decides what they mean.
class EspBootDeps : public BootDeps {
 public:
  // `showUi` builds the UiHost over the started controller (under the LVGL lock).
  EspBootDeps(EspHardware& hw, NvsSettingsStore& settings, EspPmicReader& pmic, std::function<void()> showUi)
      : hw_(hw), settings_(settings), pmic_(pmic), showUi_(std::move(showUi)) {}

  void initLogging() override;
  KvOpenStatus openStorage() override { return settings_.open(); }
  bool initDisplay() override;
  bool initTouch() override;
  bool probePmic() override;
  void showUi() override { showUi_(); }
  void logFault(const char* code) override;

 private:
  EspHardware& hw_;
  NvsSettingsStore& settings_;
  EspPmicReader& pmic_;
  std::function<void()> showUi_;
};

}  // namespace padel::firmware
