#include "placeholder_screen.h"

#include "design_tokens.gen.h"
#include "fonts.gen.h"

namespace padel::sim {

void showPlaceholderScreen(lv_display_t* display, i18n::Locale locale) {
  lv_obj_t* screen = lv_display_get_screen_active(display);
  lv_obj_set_style_bg_color(screen, lv_color_hex(tokens::kColorBg), 0);
  lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);

  lv_obj_t* label = lv_label_create(screen);
  lv_label_set_text(label, i18n::rawText(locale, i18n::Key::StartupLoading));
  lv_obj_set_style_text_font(label, fonts::kStyleFonts[0].font, 0);
  lv_obj_set_style_text_color(label, lv_color_hex(tokens::kColorTextPrimary), 0);
  lv_obj_center(label);
}

}  // namespace padel::sim
