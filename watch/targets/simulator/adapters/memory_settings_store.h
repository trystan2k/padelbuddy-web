#pragma once

#include "ports/settings_store.h"

namespace padel::sim {

// Process-local preferences. Nothing touches disk; share one instance between controllers
// to model a reboot of the same device.
class MemorySettingsStore : public ports::SettingsStore {
 public:
  std::optional<core::StoredSettings> load() const override {
    if (failLoad) {
      return std::nullopt;
    }
    return record;
  }
  bool save(const core::StoredSettings& next) override {
    ++saveAttempts;
    if (failSave || failNextSave) {
      failNextSave = false;
      return false;
    }
    record = next;
    ++writes;
    return true;
  }

  std::optional<core::StoredSettings> record;  // seedable raw record, valid or not
  bool failSave = false;      // simulator/test fault switches
  bool failNextSave = false;
  bool failLoad = false;
  int writes = 0;             // successful writes
  int saveAttempts = 0;       // every save() call, failed ones too
};

}  // namespace padel::sim
