#pragma once

#include <functional>
#include <string>
#include <vector>

#include "adapters/panel_power.h"

namespace padel::testing {

class FakePanelDriver : public firmware::PanelDriver {
 public:
  bool setPanelOn(bool on) override {
    calls.push_back(on ? "on" : "off");
    if (onPanel) {
      onPanel(on);
    }
    return !failOn;
  }
  bool setBrightness(int percent) override {
    calls.push_back("b" + std::to_string(percent));
    return !failBrightness;
  }

  std::vector<std::string> calls;
  std::function<void(bool)> onPanel;  // observes the controller state at each panel call
  bool failOn = false;
  bool failBrightness = false;
};

}  // namespace padel::testing
