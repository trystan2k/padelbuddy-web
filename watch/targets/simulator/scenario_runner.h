#pragma once

#include <string>
#include <vector>

#include "sim_world.h"

namespace padel::sim {

// Fixture IDs, the same names as docs/design/screens/<lang>/<id>.png. An explicit list,
// not a glob: dim, settings, sync and mode screens belong to other slices.
const std::vector<std::string>& fixtureIds();

// Fixed instant for captures; a whole number of spinner turns, so the phase is zero.
inline constexpr std::uint64_t kFixtureTimeMs = 60000;

// Drive the real controller with local events and fake time until it reaches the
// fixture's state, then freeze the clock. Returns false for an unknown ID.
bool playFixture(SimWorld& world, const std::string& id);

}  // namespace padel::sim
