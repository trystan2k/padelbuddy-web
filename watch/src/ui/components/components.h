#pragma once

#include <string>

#include "lvgl.h"
#include "ui/presenter/view_model.h"
#include "ui/theme/theme.h"

namespace padel::ui {

struct Rect {
  int x = 0;
  int y = 0;
  int w = 0;
  int h = 0;
  bool contains(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

// Every widget is a child of the screen with absolute coordinates: no scrolling, no
// click bubbling, no LVGL input handling. Pointer input goes through the core gesture
// path instead.
lv_obj_t* box(lv_obj_t* parent, Rect r, std::uint32_t bg, int radius, int borderWidth = 0,
              std::uint32_t border = 0);
// Single line (clipped) or wrapped text. Upper-case styles are upper-cased here.
lv_obj_t* text(lv_obj_t* parent, Rect r, const std::string& s, theme::Text style, std::uint32_t ink,
               bool wrap = false, int lineHeight = 0);
// Stroked vector icon (polylines and outlines on a 24-unit grid) centred on (cx, cy).
lv_obj_t* drawIcon(lv_obj_t* parent, Icon icon, std::uint32_t ink, int px, int cx, int cy);
lv_obj_t* spinnerArc(lv_obj_t* parent, Rect r, std::uint32_t ink, int thickness, int phaseDeg,
                     bool track = true, int sweepDeg = 100);
int textWidth(const std::string& s, theme::Text style);

}  // namespace padel::ui
