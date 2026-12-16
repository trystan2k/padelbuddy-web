#pragma once

#include "adapters/ble_hid_driver.h"
#include "ports/bond_store.h"

namespace padel::firmware {

// The stack owns the bond keys and their storage; this is only the controller's view of
// "which host is authorized". It never holds a key or an address, and forgetting removes
// that one bond, never the settings partition.
class DriverBondStore : public ports::BondStore {
 public:
  explicit DriverBondStore(BleHidDriver& driver) : driver_(driver) {}

  std::optional<ports::PeerId> bonded() const override { return driver_.bondedPeer(); }
  // The stack stored the bond when pairing completed; saving confirms that exact host.
  bool save(const ports::PeerId& peer) override {
    const auto stored = driver_.bondedPeer();
    return stored && *stored == peer;
  }
  void forget() override {
    if (const auto peer = driver_.bondedPeer()) {
      driver_.deleteBond(*peer);
    }
  }

 private:
  BleHidDriver& driver_;
};

}  // namespace padel::firmware
