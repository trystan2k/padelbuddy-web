#include "adapters/panel_power.h"

#include "adapters/fault_codes.h"

namespace padel::firmware {

void PanelPower::apply(core::DisplayState state, int brightnessPercent) {
  if (state == core::DisplayState::Asleep) {
    // Dark first, then off: the panel never goes off while still lit.
    if (!driver_.setBrightness(0) || !driver_.setPanelOn(false)) {
      fail();
    }
    return;
  }
  // Panel on before the level, so a wake never sets a brightness on a dark panel.
  if (!driver_.setPanelOn(true) || !driver_.setBrightness(brightnessPercent)) {
    fail();
  }
}

void PanelPower::fail() {
  if (onFault_) {
    onFault_(fault::kPanelPower);
  }
}

}  // namespace padel::firmware
