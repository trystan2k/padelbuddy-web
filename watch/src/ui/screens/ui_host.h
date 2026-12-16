#pragma once

#include <cstdint>
#include <functional>
#include <vector>

#include "application/remote_controller.h"
#include "lvgl.h"
#include "ui/presenter/presenter.h"
#include "ui/screens/screens.h"

namespace padel::ui {

// Owns the active LVGL screen. It renders the presenter's model and maps pointer input
// to the controller: remote screens feed the shared gesture path, message screens map a
// tap on a button to an operator command. It never talks to the transport.
class UiHost {
 public:
  UiHost(lv_display_t* display, application::RemoteController& controller, ViewContext context);

  // Runtime language pick: goes through the controller (disarm, cancel the gesture, save),
  // then redraws. Link state and reports are untouched.
  void setLocale(i18n::Locale locale);
  i18n::Locale locale() const { return i18n::parseLocale(controller_.state().settings.locale.c_str()); }

  // Render if the state changed or something animates.
  void refresh(std::uint64_t nowMs);
  void pointer(application::PointerEvent::Kind kind, int pointerId, int x, int y);
  // Restart request from the startup-failure screen; the host decides what a restart is.
  void setRetryInit(std::function<void()> retry) { retryInit_ = std::move(retry); }

  const ViewModel& view() const { return view_; }
  const std::vector<HitRegion>& regions() const { return built_.regions; }
  lv_obj_t* screen() const { return screen_; }
  // Screen rebuilds so far (a frame that changed nothing does not count).
  std::uint32_t renderCount() const { return renderCount_; }

 private:
  const HitRegion* hit(int x, int y) const;
  void dispatch(const HitRegion& region);
  void pick(int index);

  lv_obj_t* screen_;
  application::RemoteController& controller_;
  ViewContext context_;
  ViewModel view_;
  BuiltScreen built_;
  bool dirty_ = true;
  std::uint32_t renderCount_ = 0;
  std::function<void()> retryInit_;

  // Tap screens (messages, lists, the operator check): one pointer, release inside the
  // region it went down on.
  bool tapActive_ = false;
  int tapId_ = 0;
  int tapRegion_ = -1;
  int screenKey_ = 0;
  std::vector<int> tapSwallowed_;
};

}  // namespace padel::ui
