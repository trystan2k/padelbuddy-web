#pragma once

#include <deque>

#include "adapters/touch_router.h"

namespace padel::testing {

// Scripted samples; an empty script is "no sample".
class FakeTouchSource : public firmware::TouchSource {
 public:
  firmware::TouchRead read() override {
    if (script.empty()) {
      return {};
    }
    firmware::TouchRead r = script.front();
    script.pop_front();
    return r;
  }

  void push(std::vector<firmware::TouchPoint> points) {
    firmware::TouchRead r;
    r.status = firmware::TouchRead::Status::Ok;
    r.points = std::move(points);
    script.push_back(std::move(r));
  }
  void pushError() {
    firmware::TouchRead r;
    r.status = firmware::TouchRead::Status::Error;
    script.push_back(std::move(r));
  }

  std::deque<firmware::TouchRead> script;
};

}  // namespace padel::testing
