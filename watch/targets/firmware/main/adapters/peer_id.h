#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "ports/bond_store.h"

namespace padel::firmware {

// Opaque handle for a host: a one-way 32-bit digest of its 6-byte identity address. It
// identifies the bonded host across reboots and is safe to log; the address is not
// recoverable from it. A collision would only match two hosts of one in four billion.
ports::PeerId makePeerId(const std::array<std::uint8_t, 6>& address);
using Address = std::array<std::uint8_t, 6>;

// One stored bond as the stack reports it. `stackAddress` is what the stack uses to remove or
// address the device; `staticAddress` is the identity address from the peer's identity key, valid
// only when `pidKeyPresent`. A host that connects with a resolvable private address is the
// same host as its bond record, whatever address the live link shows.
struct BondAddresses {
  Address stackAddress{};
  bool pidKeyPresent = false;
  Address staticAddress{};
};

// The address that names the host: the identity address when the identity key is present and
// not all zero, else the stack's address. Every PeerId comes from this one choice, for a live
// link and for a stored bond alike.
Address identityAddress(const BondAddresses& bond);
// True when `address` is the stack address or the identity address of that bond.
bool bondHasAddress(const BondAddresses& bond, const Address& address);
// Index of the bond whose PeerId is `peer`. The caller removes it by `stackAddress`, never by
// the identity address.
std::optional<std::size_t> findBondByPeer(const BondAddresses* bonds, std::size_t count, const ports::PeerId& peer);

// Same digest into a fixed buffer, for stack callbacks that must not allocate.
constexpr std::size_t kPeerIdChars = 16;
void formatPeerId(const std::array<std::uint8_t, 6>& address, char (&out)[kPeerIdChars]);

}  // namespace padel::firmware
