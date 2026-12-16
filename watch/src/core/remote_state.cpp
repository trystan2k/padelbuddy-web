#include "core/remote_state.h"

#include <algorithm>

namespace padel::core {

std::optional<hid_v2::Action> actionFor(Target target) {
  switch (target) {
    case Target::ButtonAPlus: return hid_v2::Action::AddPointA;
    case Target::ButtonAMinus: return hid_v2::Action::RemovePointA;
    case Target::ButtonBPlus: return hid_v2::Action::AddPointB;
    case Target::ButtonBMinus: return hid_v2::Action::RemovePointB;
    default: return std::nullopt;
  }
}

bool GestureTracker::swallowed(int pointerId) const {
  return std::find(swallowed_.begin(), swallowed_.end(), pointerId) != swallowed_.end();
}

void GestureTracker::swallow(int pointerId) {
  if (active_ && id_ == pointerId) {
    active_ = false;
  }
  if (!swallowed(pointerId)) {
    swallowed_.push_back(pointerId);
  }
}

void GestureTracker::cancelLive() {
  if (active_) {
    active_ = false;
    swallow(id_);
  }
}

void GestureTracker::cancelActive() { cancelLive(); }

void GestureTracker::onDown(int pointerId, Target target, std::uint64_t nowMs,
                            Eligibility eligibility) {
  if (swallowed(pointerId) || (active_ && id_ == pointerId)) {
    return;  // repeated down for a pointer already handled
  }
  if (active_ || !swallowed_.empty()) {
    // A second pointer while another is live or still down after a cancel.
    cancelLive();
    swallow(pointerId);
    return;
  }
  if (target == Target::UnlockBar && eligibility.unlock) {
    active_ = true;
    mode_ = Mode::Unlock;
  } else if ((actionFor(target) && eligibility.action) ||
             ((target == Target::DimButton || target == Target::SettingsButton) && eligibility.footer)) {
    active_ = true;
    mode_ = Mode::Press;
  } else {
    swallow(pointerId);  // nothing to do; its release must not act either
    return;
  }
  id_ = pointerId;
  origin_ = target;
  startMs_ = nowMs;
}

void GestureTracker::onMove(int pointerId, Target target) {
  if (active_ && id_ == pointerId && target != origin_) {
    cancelLive();  // dragging out cancels for good, even if the pointer comes back
  }
}

GestureResult GestureTracker::onUp(int pointerId, Target target, std::uint64_t nowMs) {
  const auto it = std::find(swallowed_.begin(), swallowed_.end(), pointerId);
  if (it != swallowed_.end()) {
    swallowed_.erase(it);
    return {};
  }
  if (!active_ || id_ != pointerId) {
    return {};  // duplicate or unknown release
  }
  active_ = false;
  if (target != origin_) {
    return {};
  }
  if (mode_ == Mode::Unlock) {
    if (nowMs - startMs_ >= holdMs_) {
      return {GestureResult::Kind::Unlock, hid_v2::Action::AddPointA, Target::None};
    }
    return {};
  }
  if (const auto action = actionFor(origin_)) {
    return {GestureResult::Kind::Fire, *action, Target::None};
  }
  return {GestureResult::Kind::Tap, hid_v2::Action::AddPointA, origin_};
}

void GestureTracker::onCancel(int pointerId) {
  if (active_ && id_ == pointerId) {
    active_ = false;
  }
  const auto it = std::find(swallowed_.begin(), swallowed_.end(), pointerId);
  if (it != swallowed_.end()) {
    swallowed_.erase(it);
  }
}

std::optional<Target> GestureTracker::pressedTarget() const {
  if (active_ && mode_ == Mode::Press) {
    return origin_;
  }
  return std::nullopt;
}

}  // namespace padel::core
