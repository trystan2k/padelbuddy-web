#pragma once

#include <cstdint>
#include <string>

#include "core/remote_state.h"
#include "ui/i18n/format.h"
#include "ui/presenter/view_model.h"

namespace padel::ui {

// Product and device data. Not translatable UI literals.
inline constexpr const char* kProductTitle = "Padel Remote";

#ifndef PADEL_WATCH_VERSION
#define PADEL_WATCH_VERSION "0.0.0"
#endif

// The language comes from the controller state (settings), not from here.
struct ViewContext {
  std::uint64_t nowMs = 0;
  std::string deviceName = "Padel Remote-3F2A";  // advertised name, example suffix
  std::string firmwareVersion = std::string("v") + PADEL_WATCH_VERSION;  // build data, not translatable
};

// Pure: controller state + locale + clock -> what to draw. Same inputs, same model.
ViewModel present(const core::RemoteState& state, const ViewContext& context);

}  // namespace padel::ui
