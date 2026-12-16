#include "adapters/peer_id.h"

#include <cstdio>

namespace padel::firmware {

ports::PeerId makePeerId(const std::array<std::uint8_t, 6>& address) {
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
  char text[16];
  std::snprintf(text, sizeof(text), "peer-%08x", static_cast<unsigned>(hash));
  return text;
}

}  // namespace padel::firmware
