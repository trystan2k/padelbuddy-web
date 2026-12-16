// PanelPower driver order and fault -> disarm, alone and through the controller.

#include "adapters/panel_power.h"

#include "fake_panel_driver.h"
#include "support/harness.h"

using namespace padel;
using namespace padel::testing;
using core::DisplayState;

namespace {

using Calls = std::vector<std::string>;

// Controller whose display power is the real PanelPower; a fault disarms like the root does.
struct Rig {
  sim::ManualClock clock;
  sim::MemoryBondStore bonds;
  sim::MemorySettingsStore settings;
  sim::FakeHidTransport hid;
  FakePanelDriver driver;
  std::vector<std::string> faults;
  firmware::PanelPower power{driver, [this](const char* code) {
                               faults.push_back(code);
                               controller.hardwareFault(code);
                             }};
  application::RemoteController controller{clock, hid, bonds, settings, power,
                                            application::RemoteControllerConfig::fromDesignTokens()};
  Rig() { hid.setSink([this](const TransportEvent& e) { controller.onTransport(e); }); }

  void pairToArmed() {
    controller.start();
    controller.onTransport(event(TransportEvent::Kind::Initialized));
    controller.operatorStartPairing();
    TransportEvent ok = peerEvent(TransportEvent::Kind::PairingSucceeded, kPeer);
    ok.pairingId = hid.lastPairingId();
    controller.onTransport(ok);
    accept();
    controller.operatorConfirmPwa();
    controller.onPointer({PointerEvent::Kind::Down, 1, Target::UnlockBar});
    clock.advance(900);
    controller.onPointer({PointerEvent::Kind::Up, 1, Target::UnlockBar});
  }
  void accept() {
    const auto sub = hid.submissions().back();
    TransportEvent e = event(TransportEvent::Kind::ReportAccepted);
    e.epoch = sub.epoch;
    e.attemptId = sub.attemptId;
    e.stage = sub.stage;
    controller.onTransport(e);
  }
};

}  // namespace

TEST("Bright and Dimmed turn the panel on, then set the level; Asleep goes dark, then off") {
  FakePanelDriver d;
  firmware::PanelPower p(d, nullptr);
  p.apply(DisplayState::Bright, 60);
  p.apply(DisplayState::Dimmed, 15);
  p.apply(DisplayState::Asleep, 0);
  p.apply(DisplayState::Bright, 60);
  CHECK((d.calls == Calls{"on", "b60", "on", "b15", "b0", "off", "on", "b60"}));
}

TEST("the controller applies boot once and suppresses duplicates") {
  Rig r;
  r.controller.start();
  r.controller.tick();
  r.controller.tick();
  CHECK((r.driver.calls == Calls{"on", "b60"}));
}

TEST("a driver failure stops the sequence and reports E-LCD02 once") {
  FakePanelDriver d;
  std::vector<std::string> faults;
  firmware::PanelPower p(d, [&](const char* code) { faults.push_back(code); });
  d.failOn = true;
  p.apply(DisplayState::Bright, 60);
  CHECK((d.calls == Calls{"on"}));  // level never set on a panel that would not turn on
  CHECK((faults == std::vector<std::string>{"E-LCD02"}));
  d.failOn = false;
  d.failBrightness = true;
  p.apply(DisplayState::Asleep, 0);
  CHECK((d.calls == Calls{"on", "b0"}));  // no panel-off after a failed dim
  CHECK_EQ(faults.size(), 2u);
}

TEST("a failed wake while armed disarms and cancels the gesture") {
  Rig r;
  r.pairToArmed();
  CHECK(r.controller.state().armed);
  r.clock.advance(60000);
  r.controller.tick();  // dimmed, still armed
  CHECK(r.controller.state().armed);
  r.driver.failBrightness = true;
  r.controller.onPointer({PointerEvent::Kind::Down, 2, Target::ButtonAPlus});  // wake touch
  CHECK_EQ(r.faults.size(), 1u);
  CHECK(!r.controller.state().armed);
  CHECK(r.hid.submissions().size() == 1u);  // only the neutral-before-ready; no command left
  r.clock.advance(30);
  r.controller.onPointer({PointerEvent::Kind::Up, 2, Target::ButtonAPlus});
  CHECK_EQ(r.hid.submissions().size(), 1u);  // the release of the cancelled touch sends nothing
}

TEST("a failure on sleep: already disarmed, stays disarmed") {
  Rig r;
  r.pairToArmed();
  r.driver.failOn = true;
  r.clock.advance(300000);
  r.controller.tick();
  CHECK(!r.controller.state().armed);
  CHECK(r.faults.size() >= 1u);
  CHECK(!r.controller.state().armed);
}

TEST("sleep powers the panel off only after the watch is disarmed") {
  Rig r;
  r.pairToArmed();
  std::vector<bool> armedAtOff;
  r.driver.onPanel = [&](bool on) {
    if (!on) {
      armedAtOff.push_back(r.controller.state().armed);
    }
  };
  r.clock.advance(300000);
  r.controller.tick();
  CHECK(!r.controller.state().armed);
  CHECK_EQ(armedAtOff.size(), 1u);
  CHECK(!armedAtOff[0]);
  CHECK(r.driver.calls.back() == "off");
}

TEST("an E-LCD02 fault latches: hwfail with the code, and the watch cannot re-arm") {
  Rig r;
  r.pairToArmed();
  r.clock.advance(300000);
  r.driver.failOn = true;  // sleep: panel off fails
  r.controller.tick();
  CHECK(!r.controller.state().armed);
  CHECK(r.controller.state().phase == core::Phase::InitFailed);
  CHECK(r.controller.state().diagnosticCode == "E-LCD02");
  r.driver.failOn = false;
  r.controller.onDisplay(application::DisplayEvent::Wake);  // wake works again
  r.controller.onPointer({PointerEvent::Kind::Down, 1, Target::UnlockBar});
  r.clock.advance(900);
  r.controller.onPointer({PointerEvent::Kind::Up, 1, Target::UnlockBar});
  CHECK(!r.controller.state().armed);
  CHECK(r.controller.state().phase == core::Phase::InitFailed);
}

TEST_MAIN()
