#pragma once

#include <cstdint>

namespace padel::ports {

// Monotonic millisecond clock. Wall time never drives hold, pairing or submit timers.
class Clock {
 public:
  virtual ~Clock() = default;
  virtual std::uint64_t nowMs() const = 0;
};

}  // namespace padel::ports
