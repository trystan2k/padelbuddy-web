#pragma once

#include <optional>

#include "core/settings.h"

namespace padel::ports {

// Persistence for watch preferences. Kept apart from BondStore: nothing here may touch
// the bonded host, and nothing in the bond path may touch preferences.
class SettingsStore {
 public:
  virtual ~SettingsStore() = default;
  // Raw record, unvalidated. nullopt when nothing is stored or it can't be read.
  virtual std::optional<core::StoredSettings> load() const = 0;
  // Returns false when the record could not be stored.
  virtual bool save(const core::StoredSettings& record) = 0;
};

}  // namespace padel::ports
