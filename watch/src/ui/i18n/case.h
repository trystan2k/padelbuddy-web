#pragma once

#include <string>
#include <string_view>

namespace padel::ui {

// Upper-case UTF-8 text for the all-caps type styles (team, strip, micro). Covers ASCII,
// Latin-1 and Latin Extended-A, the glyph set the catalogs use. Same result as the
// font generator's glyph derivation.
std::string toUpper(std::string_view utf8);

}  // namespace padel::ui
