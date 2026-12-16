#pragma once

#include <optional>
#include <string>

namespace padel::ports {

// Opaque, non-secret handle for the one authorized host. Never a full device
// address, key or credential; it is safe to log.
using PeerId = std::string;

class BondStore {
 public:
  virtual ~BondStore() = default;
  virtual std::optional<PeerId> bonded() const = 0;
  // Returns false when the bond could not be stored.
  virtual bool save(const PeerId& peer) = 0;
  virtual void forget() = 0;
};

}  // namespace padel::ports
