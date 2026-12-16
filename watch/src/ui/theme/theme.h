#pragma once

#include <cstdint>

#include "lvgl.h"

namespace padel::ui::theme {

// Text styles the HID screens use; each maps to a generated Barlow font.
enum class Text : std::uint8_t { Title, Team, Body, ButtonLg, Button, Status, Strip, Micro, Chip };

lv_color_t color(std::uint32_t rgb);
const lv_font_t* font(Text style);
bool isUpper(Text style);
int trackingPx(Text style);  // letter spacing from the token, in whole pixels

}  // namespace padel::ui::theme
