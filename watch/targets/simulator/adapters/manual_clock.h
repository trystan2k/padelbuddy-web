#pragma once

#include "ports/clock.h"

namespace padel::sim {

// Clock that moves only when told to: fake time for tests and fixture capture.
class ManualClock : public ports::Clock {
 public:
  std::uint64_t nowMs() const override { return nowMs_; }
  void advance(std::uint64_t ms) { nowMs_ += ms; }
  void set(std::uint64_t ms) { nowMs_ = ms; }

 private:
  std::uint64_t nowMs_ = 1000;  // not zero: catches "unset" timestamps
};

}  // namespace padel::sim
