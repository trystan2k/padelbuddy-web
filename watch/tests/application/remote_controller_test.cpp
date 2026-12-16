// Score-free HID controller against fake clock, fake link and in-memory bond.

#include <string>

#include "support/harness.h"

using namespace padel;
using namespace padel::testing;
using Call = FakeHidCall::Kind;

namespace {

int phase(const Harness& h) { return static_cast<int>(h.state().phase); }
int P(Phase p) { return static_cast<int>(p); }
int F(Feedback f) { return static_cast<int>(f); }

bool isZeroReport(const hid_v2::Report& r) { return r == hid_v2::kNeutralReleaseReport; }

}  // namespace

// --- startup ----------------------------------------------------------------

TEST("boot with no bond: no report, no pairing until the operator asks") {
  Harness h;
  h.boot();
  CHECK_EQ(phase(h), P(Phase::NoBond));
  CHECK(!h.state().armed && !h.state().linkUsable);
  CHECK_EQ(h.hid.calls().size(), 1u);  // Initialize only
  CHECK(h.hid.submissions().empty());
}

TEST("fatal init: safe code, controls dead, transport never used again") {
  Harness h;
  h.controller.start();
  TransportEvent fail = event(TransportEvent::Kind::InitFailed);
  fail.code = "E-HID-01";
  h.controller.onTransport(fail);
  CHECK_EQ(phase(h), P(Phase::InitFailed));
  CHECK(h.state().diagnosticCode == "E-HID-01");
  h.controller.operatorStartPairing();
  h.controller.operatorConfirmPwa();
  h.controller.onTransport(peerEvent(TransportEvent::Kind::LinkUp, kPeer));
  h.hold(Target::UnlockBar, 1000);
  CHECK_EQ(phase(h), P(Phase::InitFailed));
  CHECK_EQ(h.hid.calls().size(), 1u);  // still just Initialize
  CHECK(!h.state().armed);
}

// --- pairing ----------------------------------------------------------------

TEST("explicit pairing opens a 120 s window; cancel returns to no bond") {
  Harness h;
  h.boot();
  h.controller.operatorStartPairing();
  CHECK_EQ(phase(h), P(Phase::Pairing));
  CHECK_EQ(h.hid.calls().back().kind == Call::StartPairing, true);
  CHECK_EQ(h.hid.calls().back().windowMs, 120000u);
  h.controller.operatorCancelPairing();
  CHECK_EQ(phase(h), P(Phase::NoBond));
  CHECK_EQ(h.hid.calls().back().kind == Call::CancelPairing, true);
  CHECK(!h.bonds.bonded());
}

TEST("pairing expires after exactly 120 s and can be retried") {
  Harness h;
  h.boot();
  h.controller.operatorStartPairing();
  h.clock.advance(119999);
  h.controller.tick();
  CHECK_EQ(phase(h), P(Phase::Pairing));
  h.clock.advance(1);
  h.controller.tick();
  CHECK_EQ(phase(h), P(Phase::PairTimeout));
  CHECK_EQ(h.hid.count(Call::CancelPairing), 1u);
  // A success callback that arrives after expiry is stale: rejected, never bonded.
  h.pairingSucceeds(kPeer);
  CHECK_EQ(phase(h), P(Phase::PairTimeout));
  CHECK(!h.bonds.bonded());
  CHECK_EQ(h.hid.count(Call::RejectPeer), 1u);
  CHECK_EQ(h.controller.ignoredTransportEvents(), 1u);
  h.controller.operatorStartPairing();
  CHECK_EQ(phase(h), P(Phase::Pairing));
}

TEST("a pairing result that arrives after the deadline but before the next tick is not accepted") {
  {  // success
    Harness h;
    h.boot();
    h.controller.operatorStartPairing();
    h.clock.advance(120000);  // deadline reached, tick() has not run yet
    h.pairingSucceeds(kPeer);
    CHECK_EQ(phase(h), P(Phase::PairTimeout));
    CHECK(!h.bonds.bonded());
    CHECK_EQ(h.hid.count(Call::RejectPeer), 1u);
    CHECK_EQ(h.hid.count(Call::CancelPairing), 1u);
    CHECK(h.hid.submissions().empty());
    CHECK(!h.state().bonded);
  }
  {  // one millisecond before the deadline is still accepted
    Harness h;
    h.boot();
    h.controller.operatorStartPairing();
    h.clock.advance(119999);
    h.pairingSucceeds(kPeer);
    CHECK_EQ(phase(h), P(Phase::Paired));
    CHECK(h.bonds.bonded().has_value());
  }
  {  // failure after the deadline: the window timed out, it did not "fail"
    Harness h;
    h.boot();
    h.controller.operatorStartPairing();
    h.clock.advance(120000);
    h.pairingFails();
    CHECK_EQ(phase(h), P(Phase::PairTimeout));
    CHECK_EQ(h.hid.count(Call::CancelPairing), 1u);
  }
}

TEST("pairing results carry the window they belong to; a late result of an old window changes nothing") {
  Harness h;
  h.boot();
  h.controller.operatorStartPairing();
  const std::uint32_t first = h.hid.lastPairingId();
  h.controller.operatorCancelPairing();
  h.controller.operatorStartPairing();  // a second window
  const std::uint32_t second = h.hid.lastPairingId();
  CHECK(second != first && second != 0);
  const std::uint32_t before = h.controller.ignoredTransportEvents();

  h.pairingFailsFor(first);  // late failure of the cancelled window
  CHECK_EQ(phase(h), P(Phase::Pairing));
  h.pairingSucceedsFor(first, "peer-late");  // late success of the cancelled window
  CHECK_EQ(phase(h), P(Phase::Pairing));
  CHECK(!h.bonds.bonded());
  CHECK_EQ(h.hid.count(Call::RejectPeer), 1u);
  CHECK_EQ(h.controller.ignoredTransportEvents(), before + 2);
  h.pairingSucceedsFor(second + 7);  // an id that was never issued
  CHECK_EQ(phase(h), P(Phase::Pairing));
  CHECK(!h.bonds.bonded());

  h.pairingSucceedsFor(second);  // the current window still works
  CHECK_EQ(phase(h), P(Phase::Paired));
  CHECK(h.bonds.bonded().has_value());
}

TEST("a result from a timed-out window cannot fail or bond the retry window") {
  Harness h;
  h.boot();
  h.controller.operatorStartPairing();
  const std::uint32_t expired = h.hid.lastPairingId();
  h.clock.advance(120000);
  h.controller.tick();
  CHECK_EQ(phase(h), P(Phase::PairTimeout));
  h.controller.operatorStartPairing();
  CHECK(h.hid.lastPairingId() != expired);
  h.pairingFailsFor(expired);
  CHECK_EQ(phase(h), P(Phase::Pairing));
  h.pairingSucceedsFor(expired);
  CHECK_EQ(phase(h), P(Phase::Pairing));
  CHECK(!h.bonds.bonded());
}

TEST("pairing failure, unsupported peer and bond-store failure never bond") {
  {
    Harness h;
    h.boot();
    h.controller.operatorStartPairing();
    h.pairingFails();
    CHECK_EQ(phase(h), P(Phase::PairFailed));
    h.controller.operatorStartPairing();  // exactly one way forward
    CHECK_EQ(phase(h), P(Phase::Pairing));
  }
  {
    Harness h;
    h.boot();
    h.controller.operatorStartPairing();
    h.pairingSucceeds("peer-x", PeerSupport::Unsupported);
    CHECK_EQ(phase(h), P(Phase::PairFailed));
    CHECK(!h.bonds.bonded());
    CHECK_EQ(h.hid.count(Call::RejectPeer), 1u);
    CHECK(h.hid.submissions().empty());
  }
  {
    Harness h;
    h.boot();
    h.bonds.failSave = true;
    h.controller.operatorStartPairing();
    h.pairingSucceeds(kPeer);
    CHECK_EQ(phase(h), P(Phase::PairFailed));
    CHECK(h.hid.submissions().empty());
  }
}

TEST("stale pairing result after cancel is rejected") {
  Harness h;
  h.boot();
  h.controller.operatorStartPairing();
  h.controller.operatorCancelPairing();
  h.pairingSucceeds(kPeer);
  CHECK_EQ(phase(h), P(Phase::NoBond));
  CHECK(!h.bonds.bonded());
  CHECK_EQ(h.hid.count(Call::RejectPeer), 1u);
}

TEST("pairing failed or timed out: Cancel returns to the unpaired screen; lost link retries the known host") {
  Harness h;
  h.boot();
  h.controller.operatorStartPairing();
  h.pairingFails();
  h.controller.operatorCancelPairing();
  CHECK_EQ(phase(h), P(Phase::NoBond));
  h.controller.operatorStartPairing();
  h.clock.advance(120000);
  h.controller.tick();
  CHECK_EQ(phase(h), P(Phase::PairTimeout));
  h.controller.operatorCancelPairing();
  CHECK_EQ(phase(h), P(Phase::NoBond));

  Harness l;
  l.pairToVerify();
  l.controller.operatorRetryLink();  // not lost: ignored
  CHECK_EQ(l.hid.count(Call::StartReconnect), 0u);
  l.linkError();
  CHECK_EQ(phase(l), P(Phase::LinkLost));
  l.hid.clearCalls();
  l.controller.operatorRetryLink();
  CHECK_EQ(phase(l), P(Phase::Reconnecting));
  CHECK_EQ(l.hid.count(Call::StartReconnect), 1u);
  CHECK(l.hid.submissions().empty());  // never a resend
}

TEST("a stale LinkError from an earlier epoch cannot tear down the current session") {
  Harness h;
  h.pairToMain();
  const int oldEpoch = static_cast<int>(h.state().epoch);
  h.linkDown();
  h.reconnectToVerify();  // new epoch, link usable, verification pending
  CHECK(static_cast<int>(h.state().epoch) > oldEpoch);
  const std::uint32_t before = h.controller.ignoredTransportEvents();
  h.linkError(oldEpoch - static_cast<int>(h.state().epoch));  // error of the previous epoch
  CHECK_EQ(phase(h), P(Phase::VerifyPwa));
  CHECK(h.state().linkUsable);
  CHECK_EQ(h.controller.ignoredTransportEvents(), before + 1);
  h.controller.operatorConfirmPwa();
  CHECK_EQ(phase(h), P(Phase::Main));
  h.linkError();  // the current epoch's error is honoured
  CHECK_EQ(phase(h), P(Phase::LinkLost));
}

TEST("a stale LinkError while reconnecting is ignored too") {
  Harness h;
  h.pairToMain();
  h.linkDown();  // reconnect in progress (Main, link off)
  const int stale = -1;
  h.linkError(stale);
  CHECK_EQ(phase(h), P(Phase::Main));
  h.linkError();
  CHECK_EQ(phase(h), P(Phase::LinkLost));
}

TEST("state names the button whose attempt is in flight") {
  Harness h;
  h.pairToArmed();
  h.tap(Target::ButtonBMinus);
  CHECK(h.state().inFlight && *h.state().inFlight == hid_v2::Action::RemovePointB);
  h.accept(h.lastSubmit());
  h.clock.advance(40);
  h.controller.tick();
  h.accept(h.lastSubmit());
  CHECK(!h.state().inFlight);
}

// --- ready: neutral report and operator verification -------------------------

TEST("pairing success: neutral report first, then verification; Confirm locks, never arms") {
  Harness h;
  h.boot();
  h.controller.operatorStartPairing();
  h.pairingSucceeds(kPeer);
  CHECK_EQ(phase(h), P(Phase::Paired));
  CHECK(h.bonds.bonded() && *h.bonds.bonded() == kPeer);
  const auto subs = h.hid.submissions();
  CHECK_EQ(subs.size(), 1u);
  CHECK(subs[0].stage == ReportStage::Neutral && isZeroReport(subs[0].report));
  CHECK(!h.state().linkUsable);
  h.accept(subs[0]);
  CHECK_EQ(phase(h), P(Phase::VerifyPwa));
  CHECK(h.state().linkUsable && !h.state().pwaVerified && !h.state().armed);
  h.controller.operatorConfirmPwa();
  CHECK_EQ(phase(h), P(Phase::Main));
  CHECK(h.state().pwaVerified && !h.state().armed);
  CHECK_EQ(h.hid.submissions().size(), 1u);  // verification sent nothing
}

TEST("verification Cancel stays disarmed and sends nothing; no hold works before Confirm") {
  Harness h;
  h.pairToVerify();
  h.controller.operatorCancelPwa();
  CHECK_EQ(phase(h), P(Phase::VerifyPwa));
  h.hold(Target::UnlockBar, 1500);
  CHECK(!h.state().armed);
  CHECK_EQ(h.hid.submissions().size(), 1u);
}

TEST("neutral report failure or timeout: link not ready, no verification offered") {
  {
    Harness h;
    h.boot();
    h.controller.operatorStartPairing();
    h.pairingSucceeds(kPeer);
    h.reject(h.lastSubmit());
    CHECK_EQ(phase(h), P(Phase::LinkLost));
    CHECK(!h.state().linkUsable);
    CHECK_EQ(h.hid.count(Call::Disconnect), 1u);
  }
  {
    Harness h;
    h.boot();
    h.controller.operatorStartPairing();
    h.pairingSucceeds(kPeer);
    h.clock.advance(1999);
    h.controller.tick();
    CHECK_EQ(phase(h), P(Phase::Paired));
    h.clock.advance(1);
    h.controller.tick();
    CHECK_EQ(phase(h), P(Phase::LinkLost));
  }
}

TEST("known bond survives a controller reboot and reconnects only that host") {
  Harness h;
  h.pairToMain();
  // New controller and link over the same in-process bond store.
  sim::FakeHidTransport hid2;
  application::RemoteController again(h.clock, hid2, h.bonds, h.settings, h.power, application::RemoteControllerConfig::fromDesignTokens());
  again.start();
  again.onTransport(event(TransportEvent::Kind::Initialized));
  CHECK_EQ(static_cast<int>(again.state().phase), P(Phase::Reconnecting));
  CHECK(hid2.calls().back().kind == Call::StartReconnect && hid2.calls().back().peer == kPeer);
  CHECK(again.state().bonded && !again.state().armed && !again.state().pwaVerified);
  again.onTransport(peerEvent(TransportEvent::Kind::LinkUp, "peer-other"));  // unknown host
  CHECK_EQ(static_cast<int>(again.state().phase), P(Phase::Reconnecting));
  CHECK_EQ(hid2.count(Call::RejectPeer), 1u);
  CHECK(hid2.submissions().empty());
  again.onTransport(peerEvent(TransportEvent::Kind::LinkUp, kPeer, PeerSupport::Unsupported));
  CHECK_EQ(hid2.count(Call::RejectPeer), 2u);
  again.onTransport(peerEvent(TransportEvent::Kind::LinkUp, kPeer));
  CHECK_EQ(hid2.submissions().size(), 1u);  // neutral before ready
  CHECK(hid2.submissions()[0].stage == ReportStage::Neutral);
  CHECK_EQ(static_cast<int>(again.state().phase), P(Phase::Reconnecting));  // not ready until neutral accepted
}

TEST("reconnect needs a fresh explicit verification every time") {
  Harness h;
  h.pairToMain();
  h.linkError();
  h.hid.clearCalls();
  h.reconnectToVerify();  // LinkError left the bond, link recovers later
  CHECK_EQ(phase(h), P(Phase::VerifyPwa));
  CHECK(!h.state().pwaVerified && !h.state().armed);
  h.hold(Target::UnlockBar, 1000);
  CHECK(!h.state().armed);
  h.controller.operatorConfirmPwa();
  CHECK_EQ(phase(h), P(Phase::Main));
  CHECK(!h.state().armed);
}

TEST("forget host: confirmed only; bond removed; old host rejected afterwards") {
  Harness h;
  h.pairToMain();
  h.controller.operatorForgetHost(false);
  CHECK(h.bonds.bonded().has_value());
  h.controller.operatorForgetHost(true);
  CHECK(!h.bonds.bonded());
  CHECK_EQ(phase(h), P(Phase::NoBond));
  CHECK_EQ(h.hid.count(Call::ForgetPeer), 1u);
  CHECK(!h.state().linkUsable && !h.state().armed && !h.state().bonded);
  h.controller.onTransport(peerEvent(TransportEvent::Kind::LinkUp, kPeer));
  CHECK_EQ(phase(h), P(Phase::NoBond));
  CHECK_EQ(h.hid.count(Call::RejectPeer), 1u);
  // A rebooted controller starts unpaired too.
  sim::FakeHidTransport hid2;
  application::RemoteController again(h.clock, hid2, h.bonds, h.settings, h.power, application::RemoteControllerConfig::fromDesignTokens());
  again.start();
  again.onTransport(event(TransportEvent::Kind::Initialized));
  CHECK_EQ(static_cast<int>(again.state().phase), P(Phase::NoBond));
}

TEST("pairing is refused while a host is bonded") {
  Harness h;
  h.pairToMain();
  h.hid.clearCalls();
  h.controller.operatorStartPairing();
  CHECK(h.hid.calls().empty());
}

// --- unlock hold ---------------------------------------------------------------

TEST("unlock: 899 ms stays locked, 900 and more arm on release only") {
  for (const std::uint64_t ms : {899u, 900u, 901u, 2500u}) {
    Harness h;
    h.pairToMain();
    h.down(Target::UnlockBar, 1);
    CHECK(h.state().holdActive);
    h.clock.advance(ms);
    h.controller.tick();
    CHECK(!h.state().armed);  // expiry alone never arms
    h.up(Target::UnlockBar, 1);
    CHECK_EQ(h.state().armed, ms >= 900);
    CHECK_EQ(h.hid.submissions().size(), 1u);  // unlock sends nothing
  }
}

TEST("unlock races: drag out/back, second pointer, link loss, dim, wake, navigation, lock, locale") {
  const auto expectLocked = [](auto&& disturb) {
    Harness h;
    h.pairToMain();
    h.down(Target::UnlockBar, 1);
    h.clock.advance(500);
    disturb(h);
    h.clock.advance(500);
    h.up(Target::UnlockBar, 1);
    CHECK(!h.state().armed);
    CHECK_EQ(h.hid.submissions().size(), 1u);
  };
  expectLocked([](Harness& h) {
    h.move(Target::Other, 1);
    h.move(Target::UnlockBar, 1);
  });
  expectLocked([](Harness& h) { h.down(Target::UnlockBar, 2); });
  expectLocked([](Harness& h) { h.linkDown(); });
  expectLocked([](Harness& h) { h.controller.onDisplay(DisplayEvent::Dim); });
  expectLocked([](Harness& h) { h.controller.onDisplay(DisplayEvent::Sleep); });
  expectLocked([](Harness& h) { h.controller.onNavigation(); });
  expectLocked([](Harness& h) { h.controller.lock(); });
  expectLocked([](Harness& h) { h.controller.onLocaleChanged(); });
  expectLocked([](Harness& h) { h.linkError(); });
}

TEST("duplicate release after arming changes nothing") {
  Harness h;
  h.pairToMain();
  h.hold(Target::UnlockBar, 900);
  CHECK(h.state().armed);
  h.up(Target::UnlockBar, 1);
  CHECK(h.state().armed);
  CHECK_EQ(h.hid.submissions().size(), 1u);
}

TEST("manual lock disarms; a new hold is needed") {
  Harness h;
  h.pairToArmed();
  h.controller.lock();
  CHECK(!h.state().armed);
  h.tap(Target::ButtonAPlus);
  CHECK_EQ(h.hid.submissions().size(), 1u);
}

// --- sending -------------------------------------------------------------------

TEST("four actions each send exactly one down report and one neutral release, in every locale") {
  const hid_v2::Action order[4] = {hid_v2::Action::AddPointA, hid_v2::Action::RemovePointA,
                                   hid_v2::Action::AddPointB, hid_v2::Action::RemovePointB};
  const Target buttons[4] = {Target::ButtonAPlus, Target::ButtonAMinus, Target::ButtonBPlus,
                             Target::ButtonBMinus};
  for (int locale = 0; locale < 3; ++locale) {  // es-ES, en, pt-BR: the controller is locale-blind
    Harness h;
    h.pairToMain();
    for (int i = 0; i < 4; ++i) {
      h.controller.onLocaleChanged();  // switching locale disarms; the report bytes cannot change
      h.arm();
      const auto calls = h.sendAction(buttons[i]);
      CHECK_EQ(calls.size(), 2u);
      CHECK(calls[0].stage == ReportStage::Down && calls[0].report == hid_v2::kFixtures[i].downReport);
      CHECK(hid_v2::kFixtures[i].action == order[i]);
      CHECK(calls[1].stage == ReportStage::Up && isZeroReport(calls[1].report));
      CHECK_EQ(calls[0].attemptId, calls[1].attemptId);
      CHECK_EQ(calls[0].epoch, calls[1].epoch);
      CHECK(calls[0].report[2] != 0x18);  // never the global Undo key
      CHECK_EQ(F(h.state().feedback), F(Feedback::Sent));
      CHECK(!h.state().busy);
    }
  }
}

TEST("release is non-blocking: sent 40 ms after the accepted down, not before") {
  Harness h;
  h.pairToArmed();
  h.hid.clearCalls();
  h.tap(Target::ButtonAPlus);
  CHECK_EQ(h.hid.submissions().size(), 1u);
  CHECK(h.state().busy);
  h.clock.advance(10000);  // no acceptance yet: still no release
  h.controller.tick();     // (hits the watchdog instead; see the timeout test)
  CHECK(h.state().uncertain);

  Harness g;
  g.pairToArmed();
  g.hid.clearCalls();
  g.tap(Target::ButtonAPlus);
  g.accept(g.lastSubmit());
  g.clock.advance(39);
  g.controller.tick();
  CHECK_EQ(g.hid.submissions().size(), 1u);
  CHECK_EQ(static_cast<int>(g.controller.nextDeadlineMs().value() - g.clock.nowMs()), 1);
  g.clock.advance(1);
  g.controller.tick();
  CHECK_EQ(g.hid.submissions().size(), 2u);
}

TEST("sent only when both reports are accepted locally; success stays armed and toast expires") {
  Harness h;
  h.pairToArmed();
  h.tap(Target::ButtonBPlus);
  h.accept(h.lastSubmit());
  CHECK(h.state().busy);
  CHECK_EQ(F(h.state().feedback), F(Feedback::None));  // down accepted alone is not "sent"
  h.clock.advance(40);
  h.controller.tick();
  h.accept(h.lastSubmit());
  CHECK_EQ(F(h.state().feedback), F(Feedback::Sent));
  CHECK(h.state().armed && !h.state().uncertain);
  h.clock.advance(1799);
  h.controller.tick();
  CHECK_EQ(F(h.state().feedback), F(Feedback::Sent));
  h.clock.advance(1);
  h.controller.tick();
  CHECK_EQ(F(h.state().feedback), F(Feedback::None));
}

TEST("busy: a second tap sends nothing and queues nothing") {
  Harness h;
  h.pairToArmed();
  h.hid.clearCalls();
  h.tap(Target::ButtonAPlus);
  h.tap(Target::ButtonBMinus, 2);
  CHECK_EQ(h.hid.submissions().size(), 1u);
  CHECK_EQ(F(h.state().feedback), F(Feedback::Busy));
  h.accept(h.lastSubmit());
  h.clock.advance(40);
  h.controller.tick();
  h.accept(h.lastSubmit());
  CHECK_EQ(h.hid.submissions().size(), 2u);  // no queued second attempt
  h.controller.tick();
  CHECK_EQ(h.hid.submissions().size(), 2u);
}

TEST("press inside the card or released in another button sends nothing") {
  Harness h;
  h.pairToArmed();
  h.hid.clearCalls();
  h.tap(Target::Card);
  h.down(Target::ButtonAPlus, 1);
  h.move(Target::ButtonAMinus, 1);
  h.up(Target::ButtonAMinus, 1);
  h.down(Target::ButtonAPlus, 1);
  h.up(Target::ButtonBPlus, 1);
  CHECK(h.hid.submissions().empty());
}

TEST("definite down failure: not sent, disarmed, nothing to neutralize, not uncertain") {
  Harness h;
  h.pairToArmed();
  h.hid.clearCalls();
  h.tap(Target::ButtonAPlus);
  h.reject(h.lastSubmit());
  CHECK_EQ(F(h.state().feedback), F(Feedback::NotSent));
  CHECK(!h.state().armed && !h.state().busy && !h.state().uncertain);
  CHECK_EQ(h.hid.submissions().size(), 1u);
  h.clock.advance(1500);
  h.controller.tick();
  CHECK_EQ(F(h.state().feedback), F(Feedback::None));
}

TEST("local submit watchdog: unknown down result is uncertain, release is attempted once, never a resend") {
  Harness h;
  h.pairToArmed();
  h.hid.clearCalls();
  h.tap(Target::ButtonAPlus);
  h.clock.advance(1999);
  h.controller.tick();
  CHECK(!h.state().uncertain);
  h.clock.advance(1);
  h.controller.tick();
  CHECK(h.state().uncertain && !h.state().armed && !h.state().busy);
  CHECK_EQ(F(h.state().feedback), F(Feedback::Uncertain));
  const auto subs = h.hid.submissions();
  CHECK_EQ(subs.size(), 2u);  // the original down, then one neutral
  CHECK(subs[1].stage == ReportStage::Neutral && isZeroReport(subs[1].report));
  CHECK_EQ(Harness::downCount(subs), 1u);
  // Late result of the abandoned attempt is stale.
  h.accept(subs[0]);
  CHECK_EQ(h.controller.ignoredTransportEvents(), 1u);
  CHECK(h.state().uncertain);
}

TEST("uncertainty clears only after neutralization and the operator check; never relabelled sent") {
  Harness h;
  h.pairToArmed();
  h.tap(Target::ButtonAPlus);
  h.clock.advance(2000);
  h.controller.tick();
  h.controller.operatorConfirmPwa();  // neutral not accepted yet: too early
  CHECK(h.state().uncertain);
  h.hold(Target::UnlockBar, 1000);    // and no arming meanwhile
  CHECK(!h.state().armed);
  h.accept(h.lastSubmit());           // neutral accepted
  CHECK(h.state().uncertain);
  h.controller.operatorConfirmPwa();
  CHECK(!h.state().uncertain);
  CHECK(F(h.state().feedback) != F(Feedback::Sent));
  CHECK(!h.state().armed);
  h.arm();
  CHECK(h.state().armed);
}

TEST("up report rejected: uncertain, neutral attempted") {
  Harness h;
  h.pairToArmed();
  h.hid.clearCalls();
  h.tap(Target::ButtonAMinus);
  h.accept(h.lastSubmit());
  h.clock.advance(40);
  h.controller.tick();
  h.reject(h.lastSubmit());
  CHECK(h.state().uncertain && !h.state().armed);
  CHECK(h.lastSubmit().stage == ReportStage::Neutral);
}

TEST("link loss at each stage: uncertain after a down may exist, no replay on reconnect") {
  enum Where { Idle, DownPending, Interval, UpPending };
  for (const Where where : {Idle, DownPending, Interval, UpPending}) {
    Harness h;
    h.pairToArmed();
    h.hid.clearCalls();
    if (where != Idle) {
      h.tap(Target::ButtonBPlus);
    }
    if (where == Interval || where == UpPending) {
      h.accept(h.lastSubmit());
    }
    if (where == UpPending) {
      h.clock.advance(40);
      h.controller.tick();
    }
    const std::size_t before = h.hid.submissions().size();
    h.linkDown();
    CHECK(!h.state().armed && !h.state().busy && !h.state().linkUsable && !h.state().pwaVerified);
    CHECK_EQ(h.state().uncertain, where != Idle);
    CHECK_EQ(h.hid.submissions().size(), before);  // nothing sent into a dead link
    CHECK_EQ(h.hid.count(Call::StartReconnect), 1u);
    // Pending outcomes of the lost epoch are stale.
    if (where != Idle) {
      h.accept(h.hid.submissions().back());
    }
    // Reconnect: exactly one neutral report, then fresh verification, no old down.
    h.hid.clearCalls();
    h.controller.onTransport(peerEvent(TransportEvent::Kind::LinkUp, kPeer));
    const auto subs = h.hid.submissions();
    CHECK_EQ(subs.size(), 1u);
    CHECK(subs[0].stage == ReportStage::Neutral && isZeroReport(subs[0].report));
    h.accept(subs[0]);
    CHECK_EQ(phase(h), P(Phase::VerifyPwa));
    CHECK_EQ(h.state().uncertain, where != Idle);
    h.controller.operatorConfirmPwa();  // PWA confirmation alone must not replay anything
    CHECK(!h.state().uncertain && !h.state().armed);
    CHECK_EQ(h.hid.submissions().size(), 1u);
    // Recovery: fresh hold and a new tap send a new, single pair.
    h.arm();
    const auto pair = h.sendAction(Target::ButtonAPlus);
    CHECK_EQ(pair.size(), 2u);
    CHECK_EQ(Harness::downCount(pair), 1u);
  }
}

TEST("stale and duplicate outcomes are ignored") {
  Harness h;
  h.pairToArmed();
  h.hid.clearCalls();
  h.tap(Target::ButtonAPlus);
  const auto down = h.lastSubmit();
  h.accept(down);
  const std::uint32_t before = h.controller.ignoredTransportEvents();
  h.accept(down);  // duplicate of the down acceptance
  CHECK_EQ(h.controller.ignoredTransportEvents(), before + 1);
  h.clock.advance(40);
  h.controller.tick();
  const auto up = h.lastSubmit();
  TransportEvent wrongEpoch = event(TransportEvent::Kind::ReportAccepted);
  wrongEpoch.epoch = up.epoch + 5;
  wrongEpoch.attemptId = up.attemptId;
  wrongEpoch.stage = ReportStage::Up;
  h.controller.onTransport(wrongEpoch);
  CHECK(h.state().busy);
  h.accept(up);
  CHECK(!h.state().busy);
  h.accept(up);  // duplicate completion
  CHECK_EQ(F(h.state().feedback), F(Feedback::Sent));
  CHECK_EQ(h.hid.submissions().size(), 2u);
}

TEST("synchronous transport that answers inside submit is serialized") {
  Harness h;
  h.pairToArmed();
  h.hid.autoAccept = true;
  h.hid.clearCalls();
  h.tap(Target::ButtonAPlus);
  CHECK(h.state().busy);  // down accepted inline, release waits for its interval
  h.clock.advance(40);
  h.controller.tick();
  CHECK(!h.state().busy);
  CHECK_EQ(F(h.state().feedback), F(Feedback::Sent));
  CHECK_EQ(h.hid.submissions().size(), 2u);
}

// --- display and locale ------------------------------------------------------------

TEST("dim keeps the arm state; the first touch only wakes; sleep disarms") {
  Harness h;
  h.pairToArmed();
  h.hid.clearCalls();
  h.controller.onDisplay(DisplayEvent::Dim);
  CHECK(h.state().armed);
  h.tap(Target::ButtonAPlus);  // wake touch, complete gesture including release
  CHECK(h.hid.submissions().empty());
  CHECK(h.state().display == core::DisplayState::Bright && h.state().armed);
  h.tap(Target::ButtonAPlus, 2);  // second gesture scores
  CHECK_EQ(h.hid.submissions().size(), 1u);

  Harness s;
  s.pairToArmed();
  s.controller.onDisplay(DisplayEvent::Sleep);
  CHECK(!s.state().armed);
  s.controller.onDisplay(DisplayEvent::Wake);
  s.tap(Target::ButtonAPlus);
  CHECK(!s.state().armed);  // explicit re-arm required
}

TEST("dim while a hold is disarmed cancels the hold") {
  Harness h;
  h.pairToMain();
  h.down(Target::UnlockBar, 1);
  h.controller.onDisplay(DisplayEvent::Dim);
  h.controller.onDisplay(DisplayEvent::Wake);
  h.clock.advance(1000);
  h.up(Target::UnlockBar, 1);
  CHECK(!h.state().armed);
}

TEST("locale change while an attempt is in flight disarms and still finishes the release once") {
  Harness h;
  h.pairToArmed();
  h.hid.clearCalls();
  h.tap(Target::ButtonAPlus);
  h.controller.onLocaleChanged();
  CHECK(!h.state().armed);
  h.accept(h.lastSubmit());
  h.clock.advance(40);
  h.controller.tick();
  h.accept(h.lastSubmit());
  const auto subs = h.hid.submissions();
  CHECK_EQ(subs.size(), 2u);
  CHECK_EQ(Harness::downCount(subs), 1u);
  CHECK(!h.state().armed && !h.state().busy);
}

TEST("log trace carries intent, stages and outcome only") {
  Harness h;
  h.pairToArmed();
  std::string trace;
  h.controller.setLogSink([&trace](const application::LogEvent& e) {
    using K = application::LogEvent::Kind;
    trace += e.kind == K::Intent ? "I" : e.kind == K::ReportSubmitted ? (e.stage == ReportStage::Down ? "D" : "U") : "O";
  });
  h.sendAction(Target::ButtonBMinus);
  CHECK(trace == "IDUO");
}

TEST_MAIN()
