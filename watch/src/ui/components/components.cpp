#include "ui/components/components.h"

#include "design_tokens.gen.h"
#include "ui/i18n/case.h"

namespace padel::ui {

using theme::color;

lv_obj_t* box(lv_obj_t* parent, Rect r, std::uint32_t bg, int radius, int borderWidth,
              std::uint32_t border) {
  lv_obj_t* o = lv_obj_create(parent);
  lv_obj_remove_flag(o, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
  lv_obj_set_pos(o, r.x, r.y);
  lv_obj_set_size(o, r.w, r.h);
  lv_obj_set_style_pad_all(o, 0, 0);
  lv_obj_set_style_radius(o, radius, 0);
  lv_obj_set_style_bg_color(o, color(bg), 0);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(o, borderWidth, 0);
  lv_obj_set_style_border_color(o, color(border), 0);
  lv_obj_set_style_shadow_width(o, 0, 0);
  lv_obj_set_style_outline_width(o, 0, 0);
  return o;
}

int textWidth(const std::string& s, theme::Text style) {
  const std::string shown = theme::isUpper(style) ? toUpper(s) : s;
  lv_point_t size;
  lv_text_get_size(&size, shown.c_str(), theme::font(style), theme::trackingPx(style), 0, LV_COORD_MAX,
                   LV_TEXT_FLAG_NONE);
  return size.x;
}

lv_obj_t* text(lv_obj_t* parent, Rect r, const std::string& s, theme::Text style, std::uint32_t ink,
               bool wrap) {
  lv_obj_t* label = lv_label_create(parent);
  const std::string shown = theme::isUpper(style) ? toUpper(s) : s;
  const lv_font_t* font = theme::font(style);
  lv_obj_remove_flag(label, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
  lv_label_set_text(label, shown.c_str());
  lv_label_set_long_mode(label, wrap ? LV_LABEL_LONG_MODE_WRAP : LV_LABEL_LONG_MODE_CLIP);
  lv_obj_set_style_text_font(label, font, 0);
  lv_obj_set_style_text_color(label, color(ink), 0);
  lv_obj_set_style_text_letter_space(label, theme::trackingPx(style), 0);
  lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_width(label, r.w);
  const int line = lv_font_get_line_height(font);
  if (wrap) {
    lv_obj_set_pos(label, r.x, r.y);
  } else {
    lv_obj_set_height(label, line);
    lv_obj_set_pos(label, r.x, r.y + (r.h - line) / 2);  // vertical centre in the slot
  }
  return label;
}

const char* symbol(Icon icon) {
  // Stand-ins from LVGL's built-in symbol font until vector icon masks land.
  switch (icon) {
    case Icon::Product: return LV_SYMBOL_POWER;
    case Icon::Bluetooth: return LV_SYMBOL_BLUETOOTH;
    case Icon::Check: return LV_SYMBOL_OK;
    case Icon::Close: return LV_SYMBOL_CLOSE;
    case Icon::Chip: return LV_SYMBOL_WARNING;
    case Icon::Timer: return LV_SYMBOL_REFRESH;
    case Icon::NoLink: return LV_SYMBOL_WIFI;
    case Icon::Keyboard: return LV_SYMBOL_KEYBOARD;
    case Icon::Upload: return LV_SYMBOL_UPLOAD;
    case Icon::Settings: return LV_SYMBOL_SETTINGS;
    case Icon::Dim: return LV_SYMBOL_EYE_CLOSE;
    case Icon::Spinner:
    case Icon::None: return "";
  }
  return "";
}

lv_obj_t* iconGlyph(lv_obj_t* parent, Icon icon, std::uint32_t ink, int px, int cx, int cy) {
  lv_obj_t* label = lv_label_create(parent);
  const lv_font_t* font = theme::iconFont(px);
  lv_obj_remove_flag(label, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
  lv_label_set_text(label, symbol(icon));
  lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_CLIP);
  lv_obj_set_style_text_font(label, font, 0);
  lv_obj_set_style_text_color(label, color(ink), 0);
  lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
  const int w = px + 16;
  const int h = lv_font_get_line_height(font);
  lv_obj_set_size(label, w, h);
  lv_obj_set_pos(label, cx - w / 2, cy - h / 2);
  return label;
}

lv_obj_t* spinnerArc(lv_obj_t* parent, Rect r, std::uint32_t ink, int thickness, int phaseDeg,
                     bool track) {
  lv_obj_t* arc = lv_arc_create(parent);
  lv_obj_remove_flag(arc, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
  lv_obj_remove_style(arc, nullptr, LV_PART_KNOB);
  lv_obj_set_pos(arc, r.x, r.y);
  lv_obj_set_size(arc, r.w, r.h);
  lv_obj_set_style_pad_all(arc, 0, 0);
  lv_obj_set_style_arc_width(arc, thickness, LV_PART_MAIN);
  lv_obj_set_style_arc_opa(arc, track ? LV_OPA_COVER : LV_OPA_TRANSP, LV_PART_MAIN);
  lv_obj_set_style_arc_color(arc, color(tokens::kColorSurface3), LV_PART_MAIN);
  lv_obj_set_style_arc_width(arc, thickness, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(arc, color(ink), LV_PART_INDICATOR);
  lv_obj_set_style_arc_rounded(arc, true, LV_PART_INDICATOR);
  lv_arc_set_bg_angles(arc, 0, 360);
  lv_arc_set_rotation(arc, phaseDeg);
  lv_arc_set_angles(arc, 220, 320);  // a quarter-turn arc at the top, rotated by the phase
  return arc;
}

}  // namespace padel::ui
