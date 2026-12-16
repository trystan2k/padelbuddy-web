#pragma once

#include <cstdint>
#include <vector>

#include "core/remote_state.h"
#include "ui/components/components.h"
#include "ui/presenter/view_model.h"

namespace padel::ui {

// Where pointer input lands, in screen coordinates. The UI maps a pointer to one of
// these and hands the result to the controller; it never sends anything itself.
struct HitRegion {
  // Remote: reported to the controller as a target. Primary/Secondary/Tap: a tap that ends in
  // `command`. Inert: shown, never acts.
  enum class Kind : std::uint8_t { Remote, Primary, Secondary, Inert, Tap };
  Kind kind = Kind::Inert;
  core::Target target = core::Target::None;
  Rect rect;
  Command command = Command::None;
  int arg = 0;
};

struct BuiltScreen {
  std::vector<HitRegion> regions;
};

// Build the screen for `vm` under `parent` (cleaned first). `phaseDeg` pins spinners.
BuiltScreen buildScreen(lv_obj_t* parent, const ViewModel& vm, int phaseDeg);

}  // namespace padel::ui
