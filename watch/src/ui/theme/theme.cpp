#include "ui/theme/theme.h"

#include <cmath>
#include <cstring>

#include "design_tokens.gen.h"
#include "fonts.gen.h"

namespace padel::ui::theme {

namespace {

const char* name(Text style) {
  switch (style) {
    case Text::Title: return "title";
    case Text::Team: return "team";
    case Text::Body: return "body";
    case Text::ButtonLg: return "buttonLg";
    case Text::Button: return "button";
    case Text::Status: return "status";
    case Text::Strip: return "strip";
    case Text::Micro: return "micro";
    case Text::Chip: return "chip";
  }
  return "body";
}

const fonts::StyleFont& entry(Text style) {
  for (std::size_t i = 0; i < fonts::kStyleFontCount; ++i) {
    if (std::strcmp(fonts::kStyleFonts[i].name, name(style)) == 0) {
      return fonts::kStyleFonts[i];
    }
  }
  return fonts::kStyleFonts[0];
}

}  // namespace

lv_color_t color(std::uint32_t rgb) { return lv_color_hex(rgb); }

const lv_font_t* font(Text style) { return entry(style).font; }

bool isUpper(Text style) { return entry(style).upper; }

int trackingPx(Text style) {
  switch (style) {
    case Text::Team: return static_cast<int>(std::lround(tokens::kFontTeamTracking * tokens::kFontTeamSize));
    case Text::Strip: return static_cast<int>(std::lround(tokens::kFontStripTracking * tokens::kFontStripSize));
    case Text::Micro: return static_cast<int>(std::lround(tokens::kFontMicroTracking * tokens::kFontMicroSize));
    default: return 0;
  }
}

}  // namespace padel::ui::theme
