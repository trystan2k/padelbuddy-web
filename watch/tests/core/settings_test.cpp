// Settings model: sanitizing, option lists and cross-field rules. No clock, no controller.

#include <algorithm>

#include "core/settings.h"
#include "support/test.h"

using namespace padel;
using namespace padel::core;

namespace {

StoredSettings valid() { return toStored(defaultSettings()); }

bool has(const Sanitized& s, SanitizeReason reason) {
  return std::find(s.reasons.begin(), s.reasons.end(), reason) != s.reasons.end();
}

}  // namespace

TEST("defaults are 60 %, 15 %, 60 s, 300 s, es-ES, HID") {
  const Settings d = defaultSettings();
  CHECK_EQ(d.brightnessPercent, 60);
  CHECK_EQ(d.dimBrightnessPercent, 15);
  CHECK_EQ(d.dimAfterSec, 60);
  CHECK_EQ(d.sleepAfterSec, 300);
  CHECK(d.locale == "es-ES");
  CHECK(d.preferredMode == "HID");
}

TEST("missing record yields all defaults") {
  const Sanitized s = sanitize(nullptr);
  CHECK(s.settings == defaultSettings());
  CHECK(has(s, SanitizeReason::Missing));
}

TEST("a valid record round-trips untouched") {
  StoredSettings r = valid();
  r.brightnessPercent = 80;
  r.dimBrightnessPercent = 25;
  r.dimAfterSec = 30;
  r.sleepAfterSec = 600;
  r.locale = "pt-BR";
  const Sanitized s = sanitize(&r);
  CHECK(s.reasons.empty());
  CHECK(toStored(s.settings) == r);
}

TEST("unknown or old schema version yields all defaults") {
  for (int version : {0, 1, 4, 6, -1}) {
    StoredSettings r = valid();
    r.schemaVersion = version;
    r.brightnessPercent = 100;
    const Sanitized s = sanitize(&r);
    CHECK(s.settings == defaultSettings());
    CHECK(has(s, SanitizeReason::SchemaVersion));
  }
}

TEST("each field outside its option list falls back to its own default") {
  StoredSettings r = valid();
  r.locale = "en";
  r.brightnessPercent = 77;
  Sanitized s = sanitize(&r);
  CHECK_EQ(s.settings.brightnessPercent, 60);
  CHECK(s.settings.locale == "en");  // other fields keep their value
  CHECK(has(s, SanitizeReason::Brightness));

  r = valid();
  r.dimBrightnessPercent = 12;
  s = sanitize(&r);
  CHECK_EQ(s.settings.dimBrightnessPercent, 15);
  CHECK(has(s, SanitizeReason::DimBrightness));

  r = valid();
  r.dimAfterSec = 45;
  s = sanitize(&r);
  CHECK_EQ(s.settings.dimAfterSec, 60);
  CHECK(has(s, SanitizeReason::DimTimeout));

  r = valid();
  r.sleepAfterSec = 301;
  s = sanitize(&r);
  CHECK_EQ(s.settings.sleepAfterSec, 300);
  CHECK(has(s, SanitizeReason::SleepTimeout));

  r = valid();
  r.brightnessPercent = -5;
  r.dimAfterSec = 1 << 30;
  s = sanitize(&r);
  CHECK(s.settings == defaultSettings());
}

TEST("unknown, foreign or empty locale becomes Spanish") {
  for (const char* tag : {"fr", "", "es", "EN", "pt", "en-US"}) {
    StoredSettings r = valid();
    r.locale = tag;
    const Sanitized s = sanitize(&r);
    CHECK(s.settings.locale == "es-ES");
    CHECK(has(s, SanitizeReason::Locale));
  }
  for (const char* tag : {"es-ES", "en", "pt-BR"}) {
    StoredSettings r = valid();
    r.locale = tag;
    CHECK(sanitize(&r).settings.locale == tag);
  }
}

TEST("invalid preferred mode becomes HID") {
  for (const char* mode : {"", "hid", "SYNC", "Automatic"}) {
    StoredSettings r = valid();
    r.preferredMode = mode;
    const Sanitized s = sanitize(&r);
    CHECK(s.settings.preferredMode == "HID");
    CHECK(has(s, SanitizeReason::Mode));
  }
}

TEST("dim brightness at or above brightness resets both") {
  StoredSettings r = valid();
  r.brightnessPercent = 30;
  r.dimBrightnessPercent = 40;
  Sanitized s = sanitize(&r);
  CHECK_EQ(s.settings.brightnessPercent, 60);
  CHECK_EQ(s.settings.dimBrightnessPercent, 15);
  CHECK(has(s, SanitizeReason::BrightnessOrder));

  r.brightnessPercent = 30;  // equal is also invalid; 30 vs 25 is fine
  r.dimBrightnessPercent = 25;
  CHECK(sanitize(&r).reasons.empty());
}

TEST("dim timeout at or above sleep, or sleep Never, resets both") {
  StoredSettings r = valid();
  r.dimAfterSec = 120;
  r.sleepAfterSec = 120;
  Sanitized s = sanitize(&r);
  CHECK_EQ(s.settings.dimAfterSec, 60);
  CHECK_EQ(s.settings.sleepAfterSec, 300);
  CHECK(has(s, SanitizeReason::TimeoutOrder));

  r.dimAfterSec = 30;
  r.sleepAfterSec = kSleepNever;
  s = sanitize(&r);
  CHECK_EQ(s.settings.dimAfterSec, 60);
  CHECK_EQ(s.settings.sleepAfterSec, 300);
  CHECK(has(s, SanitizeReason::TimeoutOrder));
}

TEST("sanitize is idempotent") {
  StoredSettings r = valid();
  r.brightnessPercent = 30;
  r.dimBrightnessPercent = 40;
  r.sleepAfterSec = 9;
  r.locale = "fr";
  const Sanitized once = sanitize(&r);
  const StoredSettings stored = toStored(once.settings);
  const Sanitized twice = sanitize(&stored);
  CHECK(twice.settings == once.settings);
  CHECK(twice.reasons.empty());
}

TEST("option lists match the approved values; sleep ends with Never") {
  CHECK(optionValues(SettingOption::Brightness) == (std::vector<std::int32_t>{30, 45, 60, 80, 100}));
  CHECK(optionValues(SettingOption::DimBrightness) == (std::vector<std::int32_t>{5, 10, 15, 25, 40}));
  CHECK(optionValues(SettingOption::DimTimeout) == (std::vector<std::int32_t>{15, 30, 60, 120}));
  CHECK(optionValues(SettingOption::SleepTimeout) == (std::vector<std::int32_t>{120, 300, 600, 900, kSleepNever}));
}

TEST("option enablement follows the cross-field rules at defaults") {
  const Settings d = defaultSettings();  // 60 / 15 / 60 s / 300 s
  const auto enabled = [&](SettingOption o) {
    std::vector<bool> out;
    for (const auto v : optionValues(o)) {
      out.push_back(optionEnabled(o, v, d));
    }
    return out;
  };
  CHECK(enabled(SettingOption::Brightness) == (std::vector<bool>{true, true, true, true, true}));
  CHECK(enabled(SettingOption::DimBrightness) == (std::vector<bool>{true, true, true, true, true}));
  CHECK(enabled(SettingOption::DimTimeout) == (std::vector<bool>{true, true, true, true}));
  // 120 s sleep is above the 60 s dim timeout; Never is always disabled.
  CHECK(enabled(SettingOption::SleepTimeout) == (std::vector<bool>{true, true, true, true, false}));
}

TEST("option enablement at the edges") {
  Settings s = defaultSettings();
  s.brightnessPercent = 30;
  s.dimBrightnessPercent = 25;
  CHECK(optionEnabled(SettingOption::Brightness, 30, s));  // 30 > 25
  CHECK(!optionEnabled(SettingOption::DimBrightness, 40, s));  // 40 >= 30
  CHECK(!optionEnabled(SettingOption::DimBrightness, 30, s));  // equal
  CHECK(optionEnabled(SettingOption::DimBrightness, 25, s));

  s = defaultSettings();
  s.dimBrightnessPercent = 40;
  CHECK(!optionEnabled(SettingOption::Brightness, 30, s));
  CHECK(optionEnabled(SettingOption::Brightness, 45, s));

  s = defaultSettings();
  s.dimAfterSec = 120;
  s.sleepAfterSec = 300;
  CHECK(!optionEnabled(SettingOption::SleepTimeout, 120, s));  // equal to dim timeout
  CHECK(optionEnabled(SettingOption::SleepTimeout, 300, s));
  s.dimAfterSec = 15;
  s.sleepAfterSec = 120;
  CHECK(!optionEnabled(SettingOption::DimTimeout, 120, s));  // equal to sleep
  CHECK(optionEnabled(SettingOption::DimTimeout, 60, s));
}

TEST("optionCurrent reads the edited field") {
  Settings s = defaultSettings();
  CHECK_EQ(optionCurrent(SettingOption::Brightness, s), 60);
  CHECK_EQ(optionCurrent(SettingOption::DimBrightness, s), 15);
  CHECK_EQ(optionCurrent(SettingOption::DimTimeout, s), 60);
  CHECK_EQ(optionCurrent(SettingOption::SleepTimeout, s), 300);
}

TEST_MAIN()
