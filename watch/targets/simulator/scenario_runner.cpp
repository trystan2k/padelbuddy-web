#include "scenario_runner.h"

#include <algorithm>

#include "core/settings.h"

namespace padel::sim {

using core::Target;
using application::PointerEvent;

namespace {

void boot(SimWorld& w) {
  w.controller.start();
  w.initOk();
}

void pairToVerify(SimWorld& w) {
  boot(w);
  w.controller.operatorStartPairing();
  w.pairingSucceeds();
  w.acceptLast();  // neutral report accepted by the local link
}

void pairToMain(SimWorld& w) {
  pairToVerify(w);
  w.controller.operatorConfirmPwa();
}

void pointer(SimWorld& w, PointerEvent::Kind kind, Target target) {
  w.controller.onPointer({kind, 1, target});
}

void tap(SimWorld& w, Target target) {
  pointer(w, PointerEvent::Kind::Down, target);
  w.clock.advance(30);
  pointer(w, PointerEvent::Kind::Up, target);
}

void arm(SimWorld& w) {
  pointer(w, PointerEvent::Kind::Down, Target::UnlockBar);
  w.clock.advance(900);
  pointer(w, PointerEvent::Kind::Up, Target::UnlockBar);
}

void finishAttempt(SimWorld& w) {
  w.acceptLast();         // down accepted
  w.clock.advance(40);
  w.controller.tick();    // release due
  w.acceptLast();         // release accepted
}

}  // namespace

const std::vector<std::string>& fixtureIds() {
  static const std::vector<std::string> ids = {
      "startup", "hwfail",      "pair",       "pairing",       "paired",     "pairfail",
      "pairtimeout", "verifyPwa", "lock",       "remoteLocked",  "remote",     "remoteSent",
      "remoteBusy",  "remoteNotSent", "remoteOff", "lost",       "reconnect",
  };
  return ids;
}

const std::vector<std::string>& pendingFixtureIds() {
  static const std::vector<std::string> ids = {
      "remoteDimmed", "dimmed",       "asleep",   "settingsRemote", "settings",
      "language",     "brightness",   "dimBrightness", "dimTimeout", "sleepTimeout",
      "settingsSaveErr", "about",     "lowbat",   "nobattery",
  };
  return ids;
}

namespace {

void openPage(SimWorld& w, core::Route page) {
  pairToMain(w);
  w.controller.openSettings();
  w.controller.openPage(page);
}

void sleepNow(SimWorld& w) {
  w.clock.advance(300000);
  w.controller.tick();
}

bool playSettingsFixture(SimWorld& w, const std::string& id) {
  using core::Route;
  if (id == "remoteDimmed") {
    pairToMain(w);
    arm(w);
    tap(w, Target::DimButton);
  } else if (id == "dimmed") {
    pairToMain(w);
    arm(w);
    w.clock.advance(60000);
    w.controller.tick();
  } else if (id == "asleep") {
    pairToMain(w);
    arm(w);
    sleepNow(w);
  } else if (id == "settingsRemote") {
    pairToMain(w);
    arm(w);
    tap(w, Target::SettingsButton);
  } else if (id == "settings") {
    pairToMain(w);
    tap(w, Target::SettingsButton);
  } else if (id == "language") {
    openPage(w, Route::Language);
  } else if (id == "brightness") {
    openPage(w, Route::Brightness);
  } else if (id == "dimBrightness") {
    openPage(w, Route::DimBrightness);
  } else if (id == "dimTimeout") {
    openPage(w, Route::DimTimeout);
  } else if (id == "sleepTimeout") {
    openPage(w, Route::SleepTimeout);
  } else if (id == "settingsSaveErr") {
    w.settings.failNextSave = true;
    openPage(w, Route::Brightness);
    w.controller.setBrightness(80);
  } else if (id == "about") {
    openPage(w, Route::About);
  } else if (id == "lowbat") {
    pairToMain(w);
    arm(w);
    w.controller.onBattery(8);
  } else if (id == "nobattery") {
    pairToMain(w);
    arm(w);
    w.controller.onBattery(std::nullopt);
  } else {
    return false;
  }
  return true;
}

}  // namespace

bool playFixture(SimWorld& w, const std::string& id) {
  const auto& ids = fixtureIds();
  const auto& pending = pendingFixtureIds();
  const bool settingsFixture = std::find(pending.begin(), pending.end(), id) != pending.end();
  if (!settingsFixture && std::find(ids.begin(), ids.end(), id) == ids.end()) {
    return false;
  }
  w.clock.set(1000);
  if (settingsFixture) {
    playSettingsFixture(w, id);
    w.clock.set(kFixtureTimeMs);
    return true;
  }
  if (id == "startup") {
    w.controller.start();
  } else if (id == "hwfail") {
    w.controller.start();
    w.initFail("E-TP01");
  } else if (id == "pair") {
    boot(w);
  } else if (id == "pairing") {
    boot(w);
    w.controller.operatorStartPairing();
  } else if (id == "paired") {
    boot(w);
    w.controller.operatorStartPairing();
    w.pairingSucceeds();
  } else if (id == "pairfail") {
    boot(w);
    w.controller.operatorStartPairing();
    w.pairingFails();
  } else if (id == "pairtimeout") {
    boot(w);
    w.controller.operatorStartPairing();
    w.clock.advance(120000);
    w.controller.tick();
    tap(w, Target::None);  // 120 s idle dimmed the display; the wake touch brings it back
  } else if (id == "verifyPwa") {
    pairToVerify(w);
  } else if (id == "lock") {
    // Disarmed by sleep: arm, sleep 300 s, then the wake touch (swallowed) lands on the lock screen.
    pairToMain(w);
    arm(w);
    sleepNow(w);
    tap(w, Target::UnlockBar);
  } else if (id == "remoteLocked") {
    pairToMain(w);
  } else if (id == "remote") {
    pairToMain(w);
    arm(w);
  } else if (id == "remoteSent") {
    pairToMain(w);
    arm(w);
    tap(w, Target::ButtonBPlus);
    finishAttempt(w);
    pointer(w, PointerEvent::Kind::Down, Target::ButtonBPlus);  // press styling over the toast
  } else if (id == "remoteBusy") {
    pairToMain(w);
    arm(w);
    tap(w, Target::ButtonAPlus);  // down submitted, no result yet
    pointer(w, PointerEvent::Kind::Down, Target::ButtonBPlus);  // second input while busy
  } else if (id == "remoteNotSent") {
    pairToMain(w);
    arm(w);
    tap(w, Target::ButtonAPlus);
    w.rejectLast();
  } else if (id == "remoteOff") {
    pairToMain(w);
    w.linkDown();
  } else if (id == "lost") {
    pairToVerify(w);
    w.linkError();
  } else if (id == "reconnect") {
    w.bonds.save(SimWorld::kPeer);  // a known host from an earlier session
    boot(w);
  }
  w.clock.set(kFixtureTimeMs);
  return true;
}

}  // namespace padel::sim
