#include "ui/screens/ui_host.h"

#include <algorithm>

#include "design_tokens.gen.h"

namespace padel::ui {

using application::PointerEvent;

UiHost::UiHost(lv_display_t* display, application::RemoteController& controller, ViewContext context)
    : screen_(lv_display_get_screen_active(display)), controller_(controller), context_(std::move(context)) {
  controller_.setObserver([this](const core::RemoteState&) { dirty_ = true; });
}

void UiHost::setLocale(i18n::Locale locale) {
  controller_.onLocaleChanged();  // invalidates the gesture and disarms
  tapActive_ = false;
  tapSwallowed_.clear();
  context_.locale = locale;
  dirty_ = true;
}

void UiHost::refresh(std::uint64_t nowMs) {
  context_.nowMs = nowMs;
  ViewModel next = present(controller_.state(), context_);
  const bool animating = next.status.icon == Icon::Spinner || next.message.ringArc.has_value() ||
                         next.remote.pending.has_value() || next.remote.holdActive;
  if (!dirty_ && !animating) {
    return;
  }
  dirty_ = false;
  ++renderCount_;
  if (next.kind != view_.kind) {
    tapActive_ = false;  // a tap never survives a screen change
  }
  view_ = std::move(next);
  const int phase = static_cast<int>(nowMs % tokens::kMotionSpinnerTurn * 360 / tokens::kMotionSpinnerTurn);
  built_ = buildScreen(screen_, view_, phase);
}

const HitRegion* UiHost::hit(int x, int y) const {
  for (const HitRegion& region : built_.regions) {
    if (region.rect.contains(x, y)) {
      return &region;
    }
  }
  return nullptr;
}

void UiHost::pointer(PointerEvent::Kind kind, int pointerId, int x, int y) {
  const HitRegion* region = hit(x, y);
  const bool tapScreen = view_.kind == ViewModel::Kind::Message || view_.remote.check.has_value();
  if (!tapScreen) {
    const core::Target target = region ? region->target : core::Target::None;
    controller_.onPointer({kind, pointerId, target});
    return;
  }

  // Message screen (or the operator check): a tap is a press and release inside the same enabled button.
  const auto swallowed = std::find(tapSwallowed_.begin(), tapSwallowed_.end(), pointerId);
  switch (kind) {
    case PointerEvent::Kind::Down:
      if (swallowed != tapSwallowed_.end() || (tapActive_ && tapId_ == pointerId)) {
        return;
      }
      if (tapActive_ || !tapSwallowed_.empty()) {  // second pointer cancels both
        if (tapActive_) {
          tapSwallowed_.push_back(tapId_);
        }
        tapActive_ = false;
        tapSwallowed_.push_back(pointerId);
        return;
      }
      if (region && (region->kind == HitRegion::Kind::Primary || region->kind == HitRegion::Kind::Secondary)) {
        tapActive_ = true;
        tapId_ = pointerId;
        tapKind_ = region->kind;
      } else {
        tapSwallowed_.push_back(pointerId);
      }
      return;
    case PointerEvent::Kind::Move:
      if (tapActive_ && tapId_ == pointerId && (!region || region->kind != tapKind_)) {
        tapActive_ = false;
        tapSwallowed_.push_back(pointerId);
      }
      return;
    case PointerEvent::Kind::Cancel:
      if (tapActive_ && tapId_ == pointerId) {
        tapActive_ = false;
      }
      tapSwallowed_.erase(std::remove(tapSwallowed_.begin(), tapSwallowed_.end(), pointerId),
                          tapSwallowed_.end());
      return;
    case PointerEvent::Kind::Up:
      if (swallowed != tapSwallowed_.end()) {
        tapSwallowed_.erase(swallowed);
        return;
      }
      if (tapActive_ && tapId_ == pointerId) {
        tapActive_ = false;
        if (region && region->kind == tapKind_) {
          const auto& action = view_.kind == ViewModel::Kind::Remote ? view_.remote.check
                               : tapKind_ == HitRegion::Kind::Primary ? view_.message.primary
                                                                       : view_.message.secondary;
          if (action) {
            dispatch(action->command);
          }
        }
      }
      return;
  }
}

void UiHost::dispatch(Command command) {
  switch (command) {
    case Command::None: return;
    case Command::Pair: controller_.operatorStartPairing(); return;
    case Command::CancelPairing: controller_.operatorCancelPairing(); return;
    case Command::ConfirmPwa: controller_.operatorConfirmPwa(); return;
    case Command::CancelPwa: controller_.operatorCancelPwa(); return;
    case Command::RetryLink: controller_.operatorRetryLink(); return;
    case Command::RetryInit:
      if (retryInit_) retryInit_();
      return;
  }
}

}  // namespace padel::ui
