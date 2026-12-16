#pragma once

#include "lvgl.h"
#include "ui/i18n/format.h"

namespace padel::sim {

// Minimal screen for the bootstrap build: localized "loading" on the product
// background. Later units replace it with the controller-driven UI.
void showPlaceholderScreen(lv_display_t* display, i18n::Locale locale);

}  // namespace padel::sim
