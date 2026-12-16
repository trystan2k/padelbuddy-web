#pragma once

#include "adapters/kv_store.h"
#include "ports/settings_store.h"

namespace padel::firmware {

inline constexpr const char* kSettingsNamespace = "settings";
inline constexpr const char* kSettingsKey = "v5";

// Settings persistence over a KvStore. The only writer of the one `settings/v5` blob.
// Load never writes or erases. When the partition is unusable the store runs degraded:
// load gives nothing and save fails, so the session-only value and the save-failed toast
// apply.
class NvsSettingsStore : public ports::SettingsStore {
 public:
  explicit NvsSettingsStore(KvStore& kv) : kv_(kv) {}

  // Boot step 2. Safe to call again.
  KvOpenStatus open() {
    status_ = kv_.open();
    return status_;
  }
  bool degraded() const { return status_ == KvOpenStatus::Failed; }
  KvOpenStatus status() const { return status_; }

  std::optional<core::StoredSettings> load() const override;
  bool save(const core::StoredSettings& record) override;

 private:
  KvStore& kv_;
  KvOpenStatus status_ = KvOpenStatus::Failed;  // degraded until open() succeeds
};

}  // namespace padel::firmware
