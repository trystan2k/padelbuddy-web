// Bootstrap checks of generated assets: typed catalog lookup, Spanish fallback,
// placeholder substitution and glyph resolution in every used LVGL style font.
//
//   bootstrap_tests <glyph-list>   # lines: "<style> <codepoint>" from generate_fonts.py list-glyphs

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <set>
#include <sstream>
#include <string>

#include "fonts.gen.h"
#include "lvgl.h"
#include "ui/i18n/format.h"

namespace {

int failures = 0;

void expect(bool ok, const std::string& what) {
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", what.c_str());
    ++failures;
  }
}

std::string hex(std::uint32_t cp) {
  char buf[16];
  std::snprintf(buf, sizeof buf, "%04X", static_cast<unsigned>(cp));
  return buf;
}

std::set<std::uint32_t> decode(const std::string& utf8) {
  std::set<std::uint32_t> out;
  std::size_t i = 0;
  while (i < utf8.size()) {
    const auto b = static_cast<unsigned char>(utf8[i]);
    std::uint32_t cp = 0;
    int extra = 0;
    if (b < 0x80) { cp = b; } else if (b < 0xE0) { cp = b & 0x1F; extra = 1; }
    else if (b < 0xF0) { cp = b & 0x0F; extra = 2; } else { cp = b & 0x07; extra = 3; }
    for (int k = 1; k <= extra; ++k) {
      cp = (cp << 6) | (static_cast<unsigned char>(utf8[i + k]) & 0x3F);
    }
    out.insert(cp);
    i += static_cast<std::size_t>(extra) + 1;
  }
  return out;
}

bool hasGlyph(const lv_font_t* font, std::uint32_t cp) {
  lv_font_glyph_dsc_t dsc;
  return lv_font_get_glyph_dsc(font, &dsc, cp, 0);
}

void testLookup() {
  using namespace padel::i18n;
  expect(std::string(rawText(Locale::EsES, Key::TeamA)) == "Pareja A", "es team.a");
  expect(std::string(rawText(Locale::En, Key::TeamA)) == "Team A", "en team.a");
  expect(std::string(rawText(Locale::PtBR, Key::TeamA)) == "Dupla A", "pt team.a");
  expect(std::string(keyName(Key::StartupHardwareErrorCode)) == "startup.hardware_error_code", "keyName");
  expect(kKeyCount == 149 && kLocaleCount == 3, "149 keys, 3 locales");
}

void testSpanishFallback() {
  using namespace padel::i18n;
  const auto unknown = static_cast<Locale>(200);
  expect(std::string(rawText(unknown, Key::TeamB)) == "Pareja B", "unknown locale -> es-ES text");
  expect(parseLocale("fr") == Locale::EsES, "unknown tag -> es-ES");
  expect(parseLocale(nullptr) == Locale::EsES, "null tag -> es-ES");
  expect(parseLocale("pt-BR") == Locale::PtBR && parseLocale("en") == Locale::En, "known tags");
  expect(std::string(rawText(Locale::En, static_cast<Key>(60000))).empty(), "unknown key is empty");
}

void testPlaceholders() {
  using namespace padel::i18n;
  const auto ok = format(Locale::En, Key::ActionAddTeam, {{Placeholder::Team, "Team A"}});
  expect(ok && *ok == "Add point: Team A", "substitute team");
  const auto pt = format(Locale::PtBR, Key::MatchSetResult,
                         {{Placeholder::Number, "2"}, {Placeholder::A, "6"}, {Placeholder::B, "4"}});
  expect(pt && *pt == "Set 2: 6\xE2\x80\x93" "4", "multi-placeholder, en dash");
  expect(!format(Locale::En, Key::ActionAddTeam, {}), "missing arg rejected");
  expect(!format(Locale::En, Key::ActionAddTeam, {{Placeholder::Code, "x"}}), "unknown arg rejected");
  expect(!format(Locale::En, Key::ActionAddTeam, {{Placeholder::Team, "a"}, {Placeholder::Team, "b"}}),
         "duplicate arg rejected");
  expect(!format(Locale::En, Key::ActionAddTeam, {{Placeholder::Team, std::string(65, 'x')}}),
         "overlong arg rejected");
  const auto injected = format(Locale::En, Key::ActionAddTeam, {{Placeholder::Team, "{team}%s"}});
  expect(injected && *injected == "Add point: {team}%s", "values are inserted verbatim");
  expect(!format(Locale::En, Key::TeamA, {{Placeholder::Team, "x"}}), "arg for placeholder-free key rejected");
}

void testCatalogGlyphs() {
  using namespace padel::i18n;
  for (std::size_t s = 0; s < padel::fonts::kStyleFontCount; ++s) {
    const auto& style = padel::fonts::kStyleFonts[s];
    if (style.upper) { continue; }  // uppercased text is covered by the generator's glyph list
    for (std::size_t l = 0; l < kLocaleCount; ++l) {
      for (std::size_t k = 0; k < kKeyCount; ++k) {
        for (std::uint32_t cp : decode(rawText(static_cast<Locale>(l), static_cast<Key>(k)))) {
          if (!hasGlyph(style.font, cp)) {
            expect(false, std::string("style ") + style.name + " lacks U+" + hex(cp) + " in " +
                              keyName(static_cast<Key>(k)));
          }
        }
      }
    }
  }
}

void testGeneratedGlyphList(const char* path) {
  std::ifstream in(path);
  expect(in.good(), std::string("glyph list readable: ") + path);
  std::string line;
  std::size_t count = 0;
  while (std::getline(in, line)) {
    std::istringstream row(line);
    std::string style;
    std::uint32_t cp = 0;
    row >> style >> cp;
    const padel::fonts::StyleFont* found = nullptr;
    for (std::size_t s = 0; s < padel::fonts::kStyleFontCount; ++s) {
      if (style == padel::fonts::kStyleFonts[s].name) { found = &padel::fonts::kStyleFonts[s]; }
    }
    expect(found != nullptr, "known style " + style);
    if (found != nullptr && !hasGlyph(found->font, cp)) {
      expect(false, "style " + style + " lacks glyph U+" + hex(cp));
    }
    ++count;
  }
  expect(count > 8 * 95, "glyph list is populated");
  // Case transformation: the upper-case styles must render accented capitals.
  for (std::size_t s = 0; s < padel::fonts::kStyleFontCount; ++s) {
    const auto& style = padel::fonts::kStyleFonts[s];
    if (style.upper) {
      for (std::uint32_t cp : {0xD1u /* Ñ */, 0xC1u, 0xC3u, 0xD5u, 0xC7u, 0x2026u}) {
        expect(hasGlyph(style.font, cp), std::string("upper style ") + style.name + " capital glyph");
      }
    }
  }
}

}  // namespace

int main(int argc, char** argv) {
  lv_init();
  testLookup();
  testSpanishFallback();
  testPlaceholders();
  testCatalogGlyphs();
  if (argc > 1) {
    testGeneratedGlyphList(argv[1]);
  } else {
    expect(false, "glyph list argument missing");
  }
  lv_deinit();
  std::printf(failures == 0 ? "bootstrap_tests: OK\n" : "bootstrap_tests: %d failure(s)\n", failures);
  return failures == 0 ? 0 : 1;
}
