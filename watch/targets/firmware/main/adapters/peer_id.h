#pragma once

#include <array>
#include <cstdint>

#include "ports/bond_store.h"

namespace padel::firmware {

// Opaque handle for a host: a one-way 32-bit digest of its 6-byte identity address. It
// identifies the bonded host across reboots and is safe to log; the address is not
// recoverable from it. A collision would only match two hosts of one in four billion.
ports::PeerId makePeerId(const std::array<std::uint8_t, 6>& address);

}  // namespace padel::firmware
