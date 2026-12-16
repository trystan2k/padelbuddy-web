#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <vector>

#include "application/remote_controller.h"

namespace padel::firmware {

struct TouchPoint {
  int id = 0;
  int x = 0;
  int y = 0;
};

struct TouchRead {
  enum class Status : std::uint8_t { NoSample, Ok, Error };
  Status status = Status::NoSample;
  std::vector<TouchPoint> points;  // every finger down in this sample (Ok only)
};

// Source of touch samples (the FT3168 behind the BSP). Polled about every 10 ms.
class TouchSource {
 public:
  virtual ~TouchSource() = default;
  virtual TouchRead read() = 0;
};

// Turns samples into pointer events per touch id. The sink is `UiHost::pointer` on
// hardware, so the controller sees every pointer in every display state and its wake rule
// decides. A read error cancels every live pointer; nothing more is sent until a clean
// release (a sample with no fingers).
class TouchRouter {
 public:
  using Sink = std::function<void(application::PointerEvent::Kind kind, int id, int x, int y)>;

  explicit TouchRouter(Sink sink) : sink_(std::move(sink)) {}

  void poll(TouchSource& source);
  std::size_t activePointers() const { return active_.size(); }

 private:
  struct Position {
    int x;
    int y;
  };

  Sink sink_;
  std::map<int, Position> active_;
  bool awaitingRelease_ = false;
};

}  // namespace padel::firmware
