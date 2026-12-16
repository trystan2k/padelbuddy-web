#pragma once

#include <functional>
#include <string>
#include <vector>

#include "adapters/boot_sequence.h"
#include "adapters/nvs_settings_store.h"

namespace padel::testing {

// Records the order of init steps; each step's result is a switch. Storage goes through a
// real NvsSettingsStore over whatever KvStore the test gives it.
class FakeBootDeps : public firmware::BootDeps {
 public:
  explicit FakeBootDeps(firmware::NvsSettingsStore& store) : store_(store) {}

  void initLogging() override { steps.push_back("log"); }
  firmware::KvOpenStatus openStorage() override {
    steps.push_back("storage");
    return store_.open();
  }
  bool initDisplay() override {
    steps.push_back("display");
    return displayOk;
  }
  bool initTouch() override {
    steps.push_back("touch");
    return touchOk;
  }
  bool probePmic() override {
    steps.push_back("pmic");
    return pmicOk;
  }
  void showUi() override {
    steps.push_back("ui");
    if (onShowUi) {
      onShowUi();
    }
  }
  void logFault(const char* code) override { faults.push_back(code); }

  bool displayOk = true;
  bool touchOk = true;
  bool pmicOk = true;
  std::function<void()> onShowUi;
  std::vector<std::string> steps;
  std::vector<std::string> faults;

 private:
  firmware::NvsSettingsStore& store_;
};

}  // namespace padel::testing
