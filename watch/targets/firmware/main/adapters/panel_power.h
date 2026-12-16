#pragma once

#include <functional>

#include "ports/display_power.h"

namespace padel::firmware {

// Panel and backlight calls. The ESP layer maps them to the BSP; each returns false on error.
class PanelDriver {
 public:
  virtual ~PanelDriver() = default;
  virtual bool setPanelOn(bool on) = 0;
  virtual bool setBrightness(int percent) = 0;
};

// Applies the controller's display state. Any driver failure stops the sequence, reports
// E-LCD02 through the fault hook and leaves the decision to the root, which disarms. No
// light or deep sleep: Asleep is panel off with touch still powered and polled.
class PanelPower : public ports::DisplayPower {
 public:
  using FaultHook = std::function<void(const char* code)>;

  PanelPower(PanelDriver& driver, FaultHook onFault) : driver_(driver), onFault_(std::move(onFault)) {}

  void apply(core::DisplayState state, int brightnessPercent) override;

 private:
  void fail();

  PanelDriver& driver_;
  FaultHook onFault_;
};

}  // namespace padel::firmware
