#include "adapters/nvs_settings_store.h"

#include "adapters/settings_codec.h"

namespace padel::firmware {

std::optional<core::StoredSettings> NvsSettingsStore::load() const {
  if (degraded()) {
    return std::nullopt;
  }
  const auto blob = kv_.getBlob(kSettingsNamespace, kSettingsKey);
  if (!blob) {
    return std::nullopt;
  }
  return decodeSettings(*blob);
}

bool NvsSettingsStore::save(const core::StoredSettings& record) {
  if (degraded()) {
    return false;
  }
  const auto blob = encodeSettings(record);
  if (!blob) {
    return false;
  }
  return kv_.setBlob(kSettingsNamespace, kSettingsKey, *blob) && kv_.commit();
}

}  // namespace padel::firmware
