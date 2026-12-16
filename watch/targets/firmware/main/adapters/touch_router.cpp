#include "adapters/touch_router.h"

#include <algorithm>

namespace padel::firmware {

using Kind = application::PointerEvent::Kind;

void TouchRouter::poll(TouchSource& source) {
  const TouchRead read = source.read();
  if (read.status == TouchRead::Status::NoSample) {
    return;  // nothing new: never synthesize an event
  }
  if (read.status == TouchRead::Status::Error) {
    for (const auto& [id, position] : active_) {
      sink_(Kind::Cancel, id, position.x, position.y);
    }
    active_.clear();
    awaitingRelease_ = true;
    return;
  }
  if (awaitingRelease_) {
    awaitingRelease_ = !read.points.empty();  // stay quiet until a clean release
    return;
  }

  // Released fingers first, so a quick lift-and-retouch keeps its order.
  for (auto it = active_.begin(); it != active_.end();) {
    const bool still = std::any_of(read.points.begin(), read.points.end(),
                                   [&](const TouchPoint& p) { return p.id == it->first; });
    if (still) {
      ++it;
    } else {
      sink_(Kind::Up, it->first, it->second.x, it->second.y);
      it = active_.erase(it);
    }
  }
  for (const TouchPoint& p : read.points) {
    auto it = active_.find(p.id);
    if (it == active_.end()) {
      active_[p.id] = {p.x, p.y};
      sink_(Kind::Down, p.id, p.x, p.y);
    } else if (it->second.x != p.x || it->second.y != p.y) {
      it->second = {p.x, p.y};
      sink_(Kind::Move, p.id, p.x, p.y);
    }
  }
}

}  // namespace padel::firmware
