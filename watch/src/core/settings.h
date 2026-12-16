#pragma once

// Watch preferences: record shape, option lists and the rules that keep a record safe.
// No ports, no I/O, no clock. Anything read back from storage goes through sanitize().

#include <cstdint>
#include <string>
#include <vector>

namespace padel::core {

inline constexpr std::int32_t kSettingsSchemaVersion = 5;
inline constexpr std::int32_t kSleepNever = 0;  // sleepAfterSec value for "Never"

inline constexpr const char* kLocaleSpanish = "es-ES";
inline constexpr const char* kLocaleEnglish = "en";
inline constexpr const char* kLocalePortuguese = "pt-BR";
inline constexpr const char* kModeHid = "HID";

// Raw record as persisted. Untrusted until sanitized.
struct StoredSettings {
  std::int32_t schemaVersion = kSettingsSchemaVersion;
  std::int32_t brightnessPercent = 0;
  std::int32_t dimBrightnessPercent = 0;
  std::int32_t dimAfterSec = 0;
  std::int32_t sleepAfterSec = 0;  // kSleepNever = never
  std::string locale;
  std::string preferredMode;

  bool operator==(const StoredSettings& o) const {
    return schemaVersion == o.schemaVersion && brightnessPercent == o.brightnessPercent &&
           dimBrightnessPercent == o.dimBrightnessPercent && dimAfterSec == o.dimAfterSec &&
           sleepAfterSec == o.sleepAfterSec && locale == o.locale && preferredMode == o.preferredMode;
  }
};

// Validated preferences the rest of the system reads.
struct Settings {
  std::int32_t brightnessPercent = 60;
  std::int32_t dimBrightnessPercent = 15;
  std::int32_t dimAfterSec = 60;
  std::int32_t sleepAfterSec = 300;
  std::string locale = kLocaleSpanish;
  std::string preferredMode = kModeHid;  // a HID-only build always writes "HID"

  bool operator==(const Settings& o) const {
    return brightnessPercent == o.brightnessPercent && dimBrightnessPercent == o.dimBrightnessPercent &&
           dimAfterSec == o.dimAfterSec && sleepAfterSec == o.sleepAfterSec && locale == o.locale &&
           preferredMode == o.preferredMode;
  }
};

enum class SettingOption : std::uint8_t { Brightness, DimBrightness, DimTimeout, SleepTimeout };

// What sanitize() had to replace. Never shown to the user; for tests and diagnostics.
enum class SanitizeReason : std::uint8_t {
  Missing,        // no record: all defaults
  SchemaVersion,  // other than the current version: all defaults
  Brightness,
  DimBrightness,
  DimTimeout,
  SleepTimeout,
  Locale,
  Mode,
  BrightnessOrder,  // dim >= brightness: both reset
  TimeoutOrder,     // dim timeout >= sleep, or sleep = Never: both reset
};

struct Sanitized {
  Settings settings;
  std::vector<SanitizeReason> reasons;
};

Settings defaultSettings();
Sanitized sanitize(const StoredSettings* stored);
StoredSettings toStored(const Settings& settings);

bool isSupportedLocale(const std::string& tag);

// Selectable values, in display order. SleepTimeout ends with kSleepNever.
std::vector<std::int32_t> optionValues(SettingOption option);
// A row stays visible when it breaks a rule but cannot be picked.
bool optionEnabled(SettingOption option, std::int32_t value, const Settings& current);
// The value the option edits in `settings`.
std::int32_t optionCurrent(SettingOption option, const Settings& settings);

}  // namespace padel::core
