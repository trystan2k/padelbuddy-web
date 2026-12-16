#pragma once

#include <cstdint>
#include <string>

#include "core/remote_state.h"
#include "ui/i18n/format.h"
#include "ui/presenter/view_model.h"

namespace padel::ui {

// Product and device data. Not translatable UI literals.
inline constexpr const char* kProductTitle = "Padel Remote";

struct ViewContext {
  i18n::Locale locale = i18n::Locale::EsES;
  std::uint64_t nowMs = 0;
  std::string deviceName = "Padel Remote-3F2A";  // advertised name, example suffix
  int batteryPercent = 82;                        // mock device telemetry
};

// Pure: controller state + locale + clock -> what to draw. Same inputs, same model.
ViewModel present(const core::RemoteState& state, const ViewContext& context);

}  // namespace padel::ui
