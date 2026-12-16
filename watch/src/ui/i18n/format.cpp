#include "ui/i18n/format.h"

#include <cstring>

namespace padel::i18n {

namespace {

// Returns the placeholder named by [begin, end), or kPlaceholderCount when unknown.
std::size_t findPlaceholder(const char* begin, const char* end) {
  const auto length = static_cast<std::size_t>(end - begin);
  for (std::size_t i = 0; i < kPlaceholderCount; ++i) {
    const char* name = placeholderName(static_cast<Placeholder>(i));
    if (std::strlen(name) == length && std::strncmp(name, begin, length) == 0) {
      return i;
    }
  }
  return kPlaceholderCount;
}

}  // namespace

std::optional<std::string> format(Locale locale, Key key, std::initializer_list<Arg> args) {
  const std::uint32_t expected = placeholderMask(key);
  std::uint32_t given = 0;
  const Arg* byName[kPlaceholderCount] = {};
  for (const Arg& arg : args) {
    const auto index = static_cast<std::size_t>(arg.name);
    if (index >= kPlaceholderCount || (given & (1u << index)) != 0 ||
        (expected & (1u << index)) == 0 || arg.value.size() > kMaxArgBytes) {
      return std::nullopt;
    }
    given |= 1u << index;
    byName[index] = &arg;
  }
  if (given != expected) {
    return std::nullopt;
  }

  std::string out;
  const char* text = rawText(locale, key);
  for (const char* p = text; *p != '\0'; ++p) {
    if (*p != '{') {
      out.push_back(*p);
      continue;
    }
    const char* close = std::strchr(p, '}');
    const std::size_t index = close == nullptr ? kPlaceholderCount : findPlaceholder(p + 1, close);
    if (index == kPlaceholderCount) {
      return std::nullopt;  // generator forbids this; fail closed
    }
    out.append(byName[index]->value);
    p = close;
  }
  return out;
}

}  // namespace padel::i18n
