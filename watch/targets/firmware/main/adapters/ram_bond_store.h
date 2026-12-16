#pragma once

#include "ports/bond_store.h"

namespace padel::firmware {

// No bond exists in this build and none can be stored: authorization is never written by
// app code until the BLE stack owns bonds.
class RamBondStore : public ports::BondStore {
 public:
  std::optional<ports::PeerId> bonded() const override { return std::nullopt; }
  bool save(const ports::PeerId&) override { return false; }
  void forget() override {}
};

}  // namespace padel::firmware
