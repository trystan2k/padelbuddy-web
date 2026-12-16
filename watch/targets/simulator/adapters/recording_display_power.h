#pragma once

#include <vector>

#include "ports/display_power.h"

namespace padel::sim {

// Logs every transition the controller applies. The simulator draws power in software
// (scrim and black frame), so this carries no panel behaviour.
class RecordingDisplayPower : public ports::DisplayPower {
 public:
  struct Call {
    core::DisplayState state;
    int percent;
    bool operator==(const Call& o) const { return state == o.state && percent == o.percent; }
  };

  void apply(core::DisplayState state, int brightnessPercent) override {
    calls.push_back({state, brightnessPercent});
  }

  std::vector<Call> calls;
};

}  // namespace padel::sim
