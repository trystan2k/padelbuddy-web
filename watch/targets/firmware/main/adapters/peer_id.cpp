#include "adapters/peer_id.h"

#include <cstdio>

namespace padel::firmware {

void formatPeerId(const std::array<std::uint8_t, 6>& address, char (&out)[kPeerIdChars]) {
  // FNV-1a over a fixed domain tag and the address.
  std::uint32_t hash = 2166136261u;
  const auto mix = [&hash](std::uint8_t byte) {
    hash ^= byte;
    hash *= 16777619u;
  };
  for (const char c : {'p', 'a', 'd', 'e', 'l', '-', 'p', 'e', 'e', 'r'}) {
    mix(static_cast<std::uint8_t>(c));
  }
  for (const std::uint8_t byte : address) {
    mix(byte);
  }
  std::snprintf(out, sizeof(out), "peer-%08x", static_cast<unsigned>(hash));
}

ports::PeerId makePeerId(const std::array<std::uint8_t, 6>& address) {
  char text[kPeerIdChars];
  formatPeerId(address, text);
  return text;
}

Address identityAddress(const BondAddresses& bond) {
  const bool hasStatic = bond.pidKeyPresent && bond.staticAddress != Address{};
  return hasStatic ? bond.staticAddress : bond.stackAddress;
}

bool bondHasAddress(const BondAddresses& bond, const Address& address) {
  return address == bond.stackAddress || address == identityAddress(bond);
}

std::optional<std::size_t> findBondByPeer(const BondAddresses* bonds, std::size_t count, const ports::PeerId& peer) {
  for (std::size_t i = 0; i < count; ++i) {
    if (makePeerId(identityAddress(bonds[i])) == peer) {
      return i;
    }
  }
  return std::nullopt;
}

}  // namespace padel::firmware
