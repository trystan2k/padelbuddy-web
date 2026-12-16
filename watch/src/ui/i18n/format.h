#pragma once

#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>

#include "i18n_catalog.gen.h"

namespace padel::i18n {

struct Arg {
  Placeholder name;
  std::string_view value;
};

// Longest accepted substituted value; keeps results bounded.
inline constexpr std::size_t kMaxArgBytes = 64;

// Complete-message substitution of named placeholders. Returns nullopt when an
// argument is missing, unknown for this message, repeated or too long, so the caller
// never shows a half-filled sentence. Values are inserted verbatim, never parsed.
std::optional<std::string> format(Locale locale, Key key, std::initializer_list<Arg> args);

}  // namespace padel::i18n
