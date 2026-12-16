#pragma once

#include "core/remote_state.h"

namespace padel::ports {

// Panel brightness and power. The controller owns the display state machine; this port
// only applies it. Duplicate states and levels are suppressed by the controller.
class DisplayPower {
 public:
  virtual ~DisplayPower() = default;
  // Bright: the configured brightness. Dimmed: the dim brightness. Asleep: 0 (panel off).
  virtual void apply(core::DisplayState state, int brightnessPercent) = 0;
};

}  // namespace padel::ports
