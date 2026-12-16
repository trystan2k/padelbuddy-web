// Settings blob codec: framing, integrity, determinism. It is not a validator.

#include "adapters/settings_codec.h"

#include "support/test.h"

using namespace padel;
using namespace padel::firmware;

namespace {

core::StoredSettings record(const char* locale = "en") {
  core::StoredSettings r = core::toStored(core::defaultSettings());
  r.locale = locale;
  return r;
}

std::vector<std::uint8_t> encoded(const core::StoredSettings& r) {
  const auto bytes = encodeSettings(r);
  CHECK(bytes.has_value());
  return bytes.value_or(std::vector<std::uint8_t>{});
}

// Rewrites the trailing CRC so only the field under test is wrong.
std::vector<std::uint8_t> resealed(std::vector<std::uint8_t> bytes) {
  const std::uint32_t crc = crc32(bytes.data(), bytes.size() - 4);
  for (int i = 0; i < 4; ++i) {
    bytes[bytes.size() - 4 + i] = static_cast<std::uint8_t>(crc >> (8 * i));
  }
  return bytes;
}

}  // namespace

TEST("crc32 matches the IEEE check value") {
  const char* s = "123456789";
  CHECK_EQ(crc32(reinterpret_cast<const std::uint8_t*>(s), 9), 0xCBF43926u);
}

TEST("every locale and option value round-trips") {
  for (const char* locale : {"es-ES", "en", "pt-BR"}) {
    for (const auto option : {core::SettingOption::Brightness, core::SettingOption::DimBrightness,
                              core::SettingOption::DimTimeout, core::SettingOption::SleepTimeout}) {
      for (const std::int32_t value : core::optionValues(option)) {
        core::StoredSettings r = record(locale);
        switch (option) {
          case core::SettingOption::Brightness: r.brightnessPercent = value; break;
          case core::SettingOption::DimBrightness: r.dimBrightnessPercent = value; break;
          case core::SettingOption::DimTimeout: r.dimAfterSec = value; break;
          case core::SettingOption::SleepTimeout: r.sleepAfterSec = value; break;
        }
        const auto back = decodeSettings(encoded(r));
        CHECK(back.has_value());
        CHECK(back && *back == r);
      }
    }
  }
}

TEST("bytes are deterministic, little-endian and at most 64") {
  const auto a = encoded(record());
  const auto b = encoded(record());
  CHECK(a == b);
  CHECK(a.size() <= 64u);
  CHECK(a[0] == 'P' && a[1] == 'B' && a[2] == 'S' && a[3] == '1');
  CHECK(a[4] == 1 && a[5] == 0);  // codec version 1
  CHECK(a[6] == 5 && a[7] == 0 && a[8] == 0 && a[9] == 0);  // schema 5
}

TEST("short, truncated and extended frames decode to nothing") {
  const auto good = encoded(record());
  CHECK(!decodeSettings({}).has_value());
  for (std::size_t n = 0; n < good.size(); ++n) {
    CHECK(!decodeSettings(std::vector<std::uint8_t>(good.begin(), good.begin() + n)).has_value());
  }
  auto longer = good;
  longer.push_back(0);
  CHECK(!decodeSettings(longer).has_value());
  CHECK(!decodeSettings(resealed(longer)).has_value());
}

TEST("bad magic, bad CRC and another codec version decode to nothing") {
  auto magic = encoded(record());
  magic[0] = 'X';
  CHECK(!decodeSettings(resealed(magic)).has_value());

  for (std::size_t i = 0; i < encoded(record()).size(); ++i) {
    auto flipped = encoded(record());
    flipped[i] ^= 0x01;
    CHECK(!decodeSettings(flipped).has_value());  // any single flipped bit is caught
  }

  auto version = encoded(record());
  version[4] = 2;
  CHECK(!decodeSettings(resealed(version)).has_value());
}

TEST("over-length strings are refused both ways") {
  core::StoredSettings r = record();
  r.locale = std::string(17, 'a');
  CHECK(!encodeSettings(r).has_value());

  auto bytes = encoded(record("en"));
  bytes[26] = 17;  // locale length field claims 17
  CHECK(!decodeSettings(resealed(bytes)).has_value());
}

TEST("NUL and invalid UTF-8 strings are refused both ways") {
  for (const std::string& bad : {std::string("e\0n", 3), std::string("\xC3"), std::string("\xC0\xAF"),
                                std::string("\xED\xA0\x80"), std::string("\xFF")}) {
    core::StoredSettings r = record();
    r.locale = bad;
    CHECK(!encodeSettings(r).has_value());
  }
  // Same bytes inside a well-formed, correctly sealed frame.
  auto bytes = encoded(record("en"));
  bytes[27] = 0xFF;  // first locale byte
  CHECK(!decodeSettings(resealed(bytes)).has_value());
  auto nul = encoded(record("en"));
  nul[28] = 0;
  CHECK(!decodeSettings(resealed(nul)).has_value());
  core::StoredSettings utf8 = record();
  utf8.locale = "pt-BR\xC3\xA9";  // valid two-byte sequence
  CHECK(encodeSettings(utf8).has_value());
}

TEST("an out-of-range record decodes raw and sanitize repairs it") {
  core::StoredSettings r = record();
  r.brightnessPercent = 999;
  r.locale = "fr";
  const auto back = decodeSettings(encoded(r));
  CHECK(back.has_value());
  CHECK_EQ(back->brightnessPercent, 999);  // the codec does not validate
  CHECK(back->locale == "fr");
  const auto fixed = core::sanitize(&*back);
  CHECK(fixed.settings == core::defaultSettings());
  CHECK(!fixed.reasons.empty());
}

TEST_MAIN()
