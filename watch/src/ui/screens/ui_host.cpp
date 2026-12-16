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
  controller_.changeLocale(i18n::localeTag(locale));  // invalidates the gesture and disarms
  tapActive_ = false;
  tapSwallowed_.clear();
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
  const int key = static_cast<int>(next.kind) * 16 + static_cast<int>(controller_.state().route);
  if (key != screenKey_) {
    tapActive_ = false;  // a tap never survives a screen change
    screenKey_ = key;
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
  // The controller sees every pointer first: it alone decides whether a touch only wakes.
  controller_.onPointer({kind, pointerId, region ? region->target : core::Target::None});
  if (controller_.wakeTouchActive()) {
    // The wake touch, and any second finger during it, never taps; a tap held under it is dropped.
    tapActive_ = false;
    tapSwallowed_.clear();
    return;
  }
  if (controller_.state().display != core::DisplayState::Bright) {
    // The screen dimmed or slept under a held touch (the pointer itself may have run the deadline):
    // that touch never completes a tap.
    tapActive_ = false;
    tapSwallowed_.clear();
    return;
  }
  const bool tapScreen = view_.kind == ViewModel::Kind::Message || view_.kind == ViewModel::Kind::List ||
                         view_.remote.check.has_value();
  if (!tapScreen) {
    return;
  }

  // A tap is a press and release inside the same enabled region.
  const int index = region ? static_cast<int>(region - built_.regions.data()) : -1;
  const bool tappable = region && (region->kind == HitRegion::Kind::Primary ||
                                   region->kind == HitRegion::Kind::Secondary || region->kind == HitRegion::Kind::Tap);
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
      if (tappable) {
        tapActive_ = true;
        tapId_ = pointerId;
        tapRegion_ = index;
      } else {
        tapSwallowed_.push_back(pointerId);
      }
      return;
    case PointerEvent::Kind::Move:
      if (tapActive_ && tapId_ == pointerId && index != tapRegion_) {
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
        if (tappable && index == tapRegion_) {
          dispatch(*region);
        }
      }
      return;
  }
}

void UiHost::pick(int index) {
  const auto at = [index](core::SettingOption option) -> std::optional<int> {
    const auto values = core::optionValues(option);
    if (index < 0 || index >= static_cast<int>(values.size())) return std::nullopt;
    return values[static_cast<std::size_t>(index)];
  };
  switch (controller_.state().route) {
    case core::Route::Language: {
      const char* tags[] = {core::kLocaleSpanish, core::kLocaleEnglish, core::kLocalePortuguese};
      if (index >= 0 && index < 3) {
        setLocale(i18n::parseLocale(tags[index]));
      }
      return;
    }
    case core::Route::Brightness:
      if (const auto v = at(core::SettingOption::Brightness)) controller_.setBrightness(*v);
      return;
    case core::Route::DimBrightness:
      if (const auto v = at(core::SettingOption::DimBrightness)) controller_.setDimBrightness(*v);
      return;
    case core::Route::DimTimeout:
      if (const auto v = at(core::SettingOption::DimTimeout)) controller_.setDimTimeout(*v);
      return;
    case core::Route::SleepTimeout:
      if (const auto v = at(core::SettingOption::SleepTimeout)) controller_.setSleepTimeout(*v);
      return;
    case core::Route::Mode:
      return;  // Remote only is already the current mode: a pick changes nothing and writes nothing
    default: return;
  }
}

void UiHost::dispatch(const HitRegion& region) {
  switch (region.command) {
    case Command::None: return;
    case Command::Pair: controller_.operatorStartPairing(); return;
    case Command::CancelPairing: controller_.operatorCancelPairing(); return;
    case Command::ConfirmPwa: controller_.operatorConfirmPwa(); return;
    case Command::CancelPwa: controller_.operatorCancelPwa(); return;
    case Command::RetryLink: controller_.operatorRetryLink(); return;
    case Command::RetryInit:
      if (retryInit_) retryInit_();
      return;
    case Command::OpenSettings: controller_.openSettings(); return;
    case Command::Back: controller_.back(); return;
    case Command::OpenPage: controller_.openPage(static_cast<core::Route>(region.arg)); return;
    case Command::Pick: pick(region.arg); return;
    case Command::Lock: controller_.lock(); return;
  }
}

}  // namespace padel::ui
