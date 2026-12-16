#include "core/settings.h"

#include <algorithm>

#include "design_tokens.gen.h"

namespace padel::core {

namespace {

template <typename Array>
bool contains(const Array& values, std::int32_t value) {
  return std::find(values.begin(), values.end(), value) != values.end();
}

bool validBrightness(std::int32_t v) { return contains(tokens::kSettingsOptionsBrightness, v); }
bool validDimBrightness(std::int32_t v) { return contains(tokens::kSettingsOptionsDimBrightness, v); }
bool validDimTimeout(std::int32_t v) { return contains(tokens::kSettingsOptionsDimAfterSec, v); }
bool validSleepTimeout(std::int32_t v) {
  return v == kSleepNever || contains(tokens::kSettingsOptionsSleepAfterSec, v);
}

}  // namespace

Settings defaultSettings() {
  Settings s;
  s.brightnessPercent = tokens::kDefaultsBrightnessPercent;
  s.dimBrightnessPercent = tokens::kDefaultsDimBrightnessPercent;
  s.dimAfterSec = tokens::kDefaultsDimAfterSec;
  s.sleepAfterSec = tokens::kDefaultsSleepAfterSec;
  return s;
}

bool isSupportedLocale(const std::string& tag) {
  return tag == kLocaleSpanish || tag == kLocaleEnglish || tag == kLocalePortuguese;
}

Sanitized sanitize(const StoredSettings* stored) {
  Sanitized out;
  out.settings = defaultSettings();
  if (stored == nullptr) {
    out.reasons.push_back(SanitizeReason::Missing);
    return out;
  }
  if (stored->schemaVersion != kSettingsSchemaVersion) {
    out.reasons.push_back(SanitizeReason::SchemaVersion);  // v1-v4 migration is a later slice
    return out;
  }
  Settings& s = out.settings;
  const Settings defaults = defaultSettings();
  const auto take = [&](bool valid, std::int32_t value, std::int32_t& field, SanitizeReason reason) {
    if (valid) {
      field = value;
    } else {
      out.reasons.push_back(reason);
    }
  };
  take(validBrightness(stored->brightnessPercent), stored->brightnessPercent, s.brightnessPercent,
       SanitizeReason::Brightness);
  take(validDimBrightness(stored->dimBrightnessPercent), stored->dimBrightnessPercent, s.dimBrightnessPercent,
       SanitizeReason::DimBrightness);
  take(validDimTimeout(stored->dimAfterSec), stored->dimAfterSec, s.dimAfterSec, SanitizeReason::DimTimeout);
  take(validSleepTimeout(stored->sleepAfterSec), stored->sleepAfterSec, s.sleepAfterSec,
       SanitizeReason::SleepTimeout);
  if (isSupportedLocale(stored->locale)) {
    s.locale = stored->locale;
  } else {
    out.reasons.push_back(SanitizeReason::Locale);
  }
  if (stored->preferredMode == kModeHid) {
    s.preferredMode = stored->preferredMode;
  } else {
    out.reasons.push_back(SanitizeReason::Mode);
  }

  if (s.dimBrightnessPercent >= s.brightnessPercent) {
    s.brightnessPercent = defaults.brightnessPercent;
    s.dimBrightnessPercent = defaults.dimBrightnessPercent;
    out.reasons.push_back(SanitizeReason::BrightnessOrder);
  }
  if (s.sleepAfterSec == kSleepNever || s.dimAfterSec >= s.sleepAfterSec) {
    s.dimAfterSec = defaults.dimAfterSec;
    s.sleepAfterSec = defaults.sleepAfterSec;
    out.reasons.push_back(SanitizeReason::TimeoutOrder);
  }
  return out;
}

StoredSettings toStored(const Settings& settings) {
  StoredSettings s;
  s.schemaVersion = kSettingsSchemaVersion;
  s.brightnessPercent = settings.brightnessPercent;
  s.dimBrightnessPercent = settings.dimBrightnessPercent;
  s.dimAfterSec = settings.dimAfterSec;
  s.sleepAfterSec = settings.sleepAfterSec;
  s.locale = settings.locale;
  s.preferredMode = settings.preferredMode;
  return s;
}

std::vector<std::int32_t> optionValues(SettingOption option) {
  const auto copy = [](const auto& array) { return std::vector<std::int32_t>(array.begin(), array.end()); };
  switch (option) {
    case SettingOption::Brightness: return copy(tokens::kSettingsOptionsBrightness);
    case SettingOption::DimBrightness: return copy(tokens::kSettingsOptionsDimBrightness);
    case SettingOption::DimTimeout: return copy(tokens::kSettingsOptionsDimAfterSec);
    case SettingOption::SleepTimeout: {
      auto values = copy(tokens::kSettingsOptionsSleepAfterSec);
      values.push_back(kSleepNever);
      return values;
    }
  }
  return {};
}

bool optionEnabled(SettingOption option, std::int32_t value, const Settings& current) {
  switch (option) {
    case SettingOption::Brightness: return value > current.dimBrightnessPercent;
    case SettingOption::DimBrightness: return value < current.brightnessPercent;
    case SettingOption::DimTimeout: return current.sleepAfterSec == kSleepNever || value < current.sleepAfterSec;
    case SettingOption::SleepTimeout: return value != kSleepNever && value > current.dimAfterSec;
  }
  return false;
}

std::int32_t optionCurrent(SettingOption option, const Settings& settings) {
  switch (option) {
    case SettingOption::Brightness: return settings.brightnessPercent;
    case SettingOption::DimBrightness: return settings.dimBrightnessPercent;
    case SettingOption::DimTimeout: return settings.dimAfterSec;
    case SettingOption::SleepTimeout: return settings.sleepAfterSec;
  }
  return 0;
}

}  // namespace padel::core
