#pragma once

#include "ports/bond_store.h"

namespace padel::sim {

// Process-local bond. Nothing touches disk, so a fresh process always starts unpaired.
class MemoryBondStore : public ports::BondStore {
 public:
  std::optional<ports::PeerId> bonded() const override { return peer_; }
  bool save(const ports::PeerId& peer) override {
    if (failSave) {
      return false;
    }
    peer_ = peer;
    return true;
  }
  void forget() override {
    ++forgets;
    peer_.reset();
  }

  bool failSave = false;  // simulator/test fault switch
  int forgets = 0;        // forget() calls, so tests can prove a path never forgot

 private:
  std::optional<ports::PeerId> peer_;
};

}  // namespace padel::sim
