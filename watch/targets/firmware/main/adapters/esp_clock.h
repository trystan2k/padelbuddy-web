#pragma once

#include "esp_timer.h"
#include "ports/clock.h"

namespace padel::firmware {

// Monotonic milliseconds since boot.
class EspClock : public ports::Clock {
 public:
  std::uint64_t nowMs() const override { return static_cast<std::uint64_t>(esp_timer_get_time() / 1000); }
};

}  // namespace padel::firmware
