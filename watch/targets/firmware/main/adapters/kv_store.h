#pragma once

#include <cstdint>
#include <optional>
#include <vector>

namespace padel::firmware {

enum class KvOpenStatus : std::uint8_t {
  Ready,      // opened as is
  Recovered,  // the settings partition was erased once and re-initialized (E-NV01)
  Failed,     // unusable: callers run degraded
};

// Blob storage for the dedicated settings partition. The ESP layer maps it to NVS; host
// tests use a fake. It never touches any other partition.
class KvStore {
 public:
  virtual ~KvStore() = default;
  virtual KvOpenStatus open() = 0;
  // nullopt when the key is missing or the read failed.
  virtual std::optional<std::vector<std::uint8_t>> getBlob(const char* ns, const char* key) const = 0;
  virtual bool setBlob(const char* ns, const char* key, const std::vector<std::uint8_t>& value) = 0;
  virtual bool commit() = 0;
};

}  // namespace padel::firmware
