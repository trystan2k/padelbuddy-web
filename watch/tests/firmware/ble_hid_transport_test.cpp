// BleHidTransport policy with the real controller and a fake radio: pairing window, bond
// restore, forget, restricted reconnect with backoff, and every way a link can vanish around
// a down/up/neutral report. Nothing here needs a radio.

#include <array>
#include <string>
#include <vector>

#include "adapters/peer_id.h"
#include "ble_hid_rig.h"
#include "support/test.h"

using namespace padel;
using namespace padel::testing;
using core::Feedback;
using core::Phase;
using core::Target;
using Call = FakeBleHidDriver::Call;
using TKind = ports::TransportEvent::Kind;

namespace {

std::uint64_t BleHidTransportDeadline() { return firmware::BleHidTransport::kSecurityDeadlineMs; }

// Bare adapter with a recording sink, for rules the controller never exercises.
struct Bare {
  sim::ManualClock clock;
  FakeBleHidDriver driver;
  std::vector<ports::TransportEvent> events;
  firmware::BleHidTransport transport{driver, clock,
                                      [this](const ports::TransportEvent& e) { events.push_back(e); }};
  Bare() { driver.setSink([this](const firmware::DriverEvent& e) { transport.onDriverEvent(e); }); }
  std::size_t count(TKind kind) const {
    std::size_t n = 0;
    for (const auto& e : events) {
      n += e.kind == kind ? 1 : 0;
    }
    return n;
  }
};

}  // namespace

// --- peer id -----------------------------------------------------------------

TEST("peer id is stable, opaque and does not contain the address") {
  const std::array<std::uint8_t, 6> a = {0xAA, 0xBB, 0xCC, 0x01, 0x02, 0x03};
  const std::array<std::uint8_t, 6> b = {0xAA, 0xBB, 0xCC, 0x01, 0x02, 0x04};
  const auto id = firmware::makePeerId(a);
  CHECK_EQ(id, firmware::makePeerId(a));
  CHECK(id != firmware::makePeerId(b));
  CHECK_EQ(id.size(), 13u);
  CHECK_EQ(id.substr(0, 5), std::string("peer-"));
  CHECK(id.find("aabbcc") == std::string::npos);
  CHECK(id.find("AABBCC") == std::string::npos);
  char fixed[firmware::kPeerIdChars];  // the allocation-free form used in stack callbacks agrees
  firmware::formatPeerId(a, fixed);
  CHECK_EQ(std::string(fixed), id);
}

// --- identity address ----------------------------------------------------------

namespace {
firmware::Address addr(std::uint8_t last) { return {0x11, 0x22, 0x33, 0x44, 0x55, last}; }
}  // namespace

TEST("a live link on a private address and its bond record name the same host") {
  firmware::BondAddresses bond;
  bond.stackAddress = addr(0xA1);  // what the stack calls the device
  bond.pidKeyPresent = true;
  bond.staticAddress = addr(0x01);  // the identity address from the identity key
  const firmware::Address live = addr(0xA1);
  CHECK_EQ(firmware::makePeerId(firmware::identityAddress(bond)), firmware::makePeerId(addr(0x01)));
  // A live address found in the bond list is named through that bond, so both paths agree.
  CHECK(firmware::bondHasAddress(bond, live));
  CHECK(firmware::bondHasAddress(bond, addr(0x01)));  // even when the live address is the identity one
  CHECK(!firmware::bondHasAddress(bond, addr(0x77)));
  CHECK(firmware::makePeerId(firmware::identityAddress(bond)) != firmware::makePeerId(live));
}

TEST("no identity key, or an all-zero one, falls back to the stack address") {
  firmware::BondAddresses bond;
  bond.stackAddress = addr(0xA1);
  bond.staticAddress = addr(0x01);
  bond.pidKeyPresent = false;  // the static address is not valid without the key
  CHECK(firmware::identityAddress(bond) == addr(0xA1));
  bond.pidKeyPresent = true;
  bond.staticAddress = firmware::Address{};
  CHECK(firmware::identityAddress(bond) == addr(0xA1));
}

TEST("a bond is found by peer id and removed by the stack address, not the identity address") {
  firmware::BondAddresses bonds[2];
  bonds[0].stackAddress = addr(0xB0);
  bonds[1].stackAddress = addr(0xA1);
  bonds[1].pidKeyPresent = true;
  bonds[1].staticAddress = addr(0x01);
  const auto found = firmware::findBondByPeer(bonds, 2, firmware::makePeerId(addr(0x01)));
  CHECK(found.has_value());
  CHECK_EQ(*found, 1u);
  CHECK(bonds[*found].stackAddress == addr(0xA1));  // what the driver passes to the removal call
  CHECK(!firmware::findBondByPeer(bonds, 2, firmware::makePeerId(addr(0xA1))).has_value());  // not named by it
  CHECK(firmware::findBondByPeer(bonds, 2, firmware::makePeerId(addr(0xB0))).has_value());
}

// --- pairing -----------------------------------------------------------------

TEST("new pairing: open advertising only in the window, bond kept, neutral report before ready") {
  BleRig r;
  r.boot();
  CHECK(r.state().phase == Phase::NoBond);
  CHECK_EQ(r.driver.count(Call::AdvertiseOpen) + r.driver.count(Call::AdvertiseBonded), 0u);

  r.controller->operatorStartPairing();
  CHECK(r.state().phase == Phase::Pairing);
  CHECK_EQ(r.driver.count(Call::AdvertiseOpen), 1u);
  CHECK(r.driver.advertising);

  r.driver.connected();
  r.driver.secured(kHost, true);
  CHECK(r.state().phase == Phase::Paired);
  CHECK(!r.driver.advertising);  // the window closes with the first result
  CHECK(r.bonds.bonded() == std::optional<ports::PeerId>(kHost));
  CHECK_EQ(r.sentCount(), 1u);
  CHECK(r.lastIsNeutral());  // neutral release first, before anything is ready
  CHECK(!r.state().linkUsable);

  r.driver.ackLast();
  CHECK(r.state().phase == Phase::VerifyPwa);
  CHECK(r.state().linkUsable);
  CHECK(!r.state().armed);
  CHECK_EQ(r.driver.count(Call::AdvertiseOpen), 1u);
}

TEST("pairing timeout closes the window and refuses a late host") {
  BleRig r;
  r.boot();
  r.controller->operatorStartPairing();
  r.advance(r.windowMs());
  r.tick();
  CHECK(r.state().phase == Phase::PairTimeout);
  CHECK(!r.driver.advertising);

  r.driver.connected();
  r.driver.secured(kHost, true);  // too late
  CHECK(r.state().phase == Phase::PairTimeout);
  CHECK_EQ(r.driver.count(Call::Disconnect), 1u);
  CHECK(!r.bonds.bonded());  // the bond the stack just made is removed again
  CHECK_EQ(r.sentCount(), 0u);
}

TEST("pairing timeout reported by the adapter first is still a timeout") {
  BleRig r;
  r.boot();
  r.controller->operatorStartPairing();
  r.advance(r.windowMs());
  r.transport->tick();  // the adapter's own deadline fires before the controller's tick
  CHECK(r.state().phase == Phase::PairTimeout);
  CHECK(!r.driver.advertising);
  CHECK_EQ(r.driver.count(Call::AdvertiseOpen), 1u);
}

TEST("cancel closes the window and drops an unfinished attempt") {
  BleRig r;
  r.boot();
  r.controller->operatorStartPairing();
  r.driver.connected();  // a central is mid-pairing
  r.controller->operatorCancelPairing();
  CHECK(r.state().phase == Phase::NoBond);
  CHECK(!r.driver.advertising);
  CHECK_EQ(r.driver.count(Call::Disconnect), 1u);
  r.driver.disconnected();

  r.driver.connected();
  r.driver.secured(kHost, true);  // nothing is listening any more
  CHECK(r.state().phase == Phase::NoBond);
  CHECK(!r.bonds.bonded());
  CHECK_EQ(r.sentCount(), 0u);
}

TEST("cancel while advertising stops the advertising") {
  BleRig r;
  r.boot();
  r.controller->operatorStartPairing();
  r.controller->operatorCancelPairing();
  CHECK(!r.driver.advertising);
  CHECK_EQ(r.driver.count(Call::StopAdvertising), 1u);
  CHECK(r.state().phase == Phase::NoBond);
}

TEST("pairing failure ends the window") {
  BleRig r;
  r.boot();
  r.controller->operatorStartPairing();
  r.driver.connected();
  r.driver.securityFailed();
  r.driver.disconnected();
  CHECK(r.state().phase == Phase::PairFailed);
  CHECK(!r.driver.advertising);
  CHECK_EQ(r.driver.count(Call::AdvertiseOpen), 1u);  // no silent re-open
  CHECK(!r.bonds.bonded());
}

TEST("an unrelated central that connects and leaves does not end the window") {
  BleRig r;
  r.boot();
  r.controller->operatorStartPairing();
  r.driver.connected();
  r.driver.disconnected();
  CHECK(r.state().phase == Phase::Pairing);
  CHECK_EQ(r.driver.count(Call::AdvertiseOpen), 2u);  // advertising resumes inside the window
  r.advance(r.windowMs());
  r.tick();
  CHECK(r.state().phase == Phase::PairTimeout);
}

TEST("an unsupported host is rejected and its bond removed") {
  BleRig r;
  r.boot();
  r.controller->operatorStartPairing();
  r.driver.connected();
  r.driver.secured(kHost, true, false);
  CHECK(r.state().phase == Phase::PairFailed);
  CHECK_EQ(r.driver.count(Call::Disconnect), 1u);
  CHECK_EQ(r.driver.deletedPeers.size(), 1u);  // whatever bond it made is removed
  CHECK(!r.bonds.bonded().has_value());
  CHECK_EQ(r.sentCount(), 0u);

}

TEST("a host the controller refuses after bonding loses its bond") {
  Bare b;
  b.driver.emit(firmware::DriverEvent::Kind::Ready);
  b.transport.startPairing(1, 1000);
  b.driver.connected();
  b.driver.secured("peer-1", true);
  CHECK_EQ(b.count(TKind::PairingSucceeded), 1u);
  b.transport.rejectPeer("peer-1");
  CHECK_EQ(b.driver.count(Call::Disconnect), 1u);
  CHECK(!b.driver.bond);
  b.driver.disconnected();
  CHECK_EQ(b.count(TKind::LinkDown), 0u);  // the controller never held this link
  CHECK(!b.driver.advertising);
}

TEST("a stack that cannot start fails pairing at once") {
  Bare b;
  b.transport.startPairing(7, 1000);  // never initialized
  CHECK_EQ(b.count(TKind::PairingFailed), 1u);
  CHECK_EQ(b.events.back().pairingId, 7u);
  CHECK_EQ(b.driver.count(Call::AdvertiseOpen), 0u);
}

TEST("init: ready, failure and a boot-forced failure") {
  BleRig ok;
  ok.boot();
  CHECK(ok.state().phase == Phase::NoBond);

  BleRig failed;
  failed.driver.readyOnInitialize = false;
  failed.boot();
  failed.driver.emit(firmware::DriverEvent::Kind::InitFailed);
  CHECK(failed.state().phase == Phase::InitFailed);

  Bare forced;
  forced.transport.failInit("E-TP01");
  forced.transport.initialize();
  CHECK_EQ(forced.count(TKind::InitFailed), 1u);
  CHECK_EQ(forced.events.back().code, std::string("E-TP01"));
  CHECK(forced.driver.calls.empty());  // the radio never starts
}

// --- bond restore, forget, restricted reconnect ------------------------------

TEST("bond restore after reboot: restricted advertising, neutral report first") {
  BleRig r;
  r.pairToMain();
  r.driver.disconnected();
  r.reboot();
  CHECK(r.state().phase == Phase::Reconnecting);
  CHECK(r.driver.advertising);
  CHECK_EQ(r.driver.calls.back() == Call::AdvertiseBonded, true);
  CHECK_EQ(r.driver.count(Call::AdvertiseOpen), 1u);  // only the original pairing window

  const std::size_t before = r.sentCount();
  r.reconnectToVerify();
  CHECK_EQ(r.sentCount(), before + 1);
  CHECK(r.lastIsNeutral());
  CHECK(r.state().phase == Phase::VerifyPwa);
  CHECK(r.state().linkUsable);
  CHECK(!r.state().armed);
}

TEST("unknown host never gets a link while reconnecting") {
  BleRig r;
  r.pairToMain();
  r.driver.disconnected();  // restricted advertising on
  const std::size_t sent = r.sentCount();

  r.driver.connected(kOtherHost);  // identified before encryption: dropped at once
  CHECK_EQ(r.driver.count(Call::Disconnect), 1u);
  r.driver.disconnected();
  CHECK(r.driver.advertising);  // back to the known host only

  r.driver.connected();
  r.driver.secured(kOtherHost, true);  // identified only after encryption
  CHECK_EQ(r.driver.count(Call::Disconnect), 2u);
  CHECK(r.driver.bond == std::optional<ports::PeerId>(kHost));  // the real bond survives
  CHECK(!r.driver.deletedPeers.empty());
  CHECK(r.driver.deletedPeers.back() == kOtherHost);
  CHECK(r.state().phase == Phase::Main);
  CHECK(!r.state().linkUsable);
  CHECK_EQ(r.sentCount(), sent);
}

TEST("a bonded host asking for a new bond outside the window is refused") {
  BleRig r;
  r.pairToMain();
  r.driver.disconnected();
  r.driver.connected();
  r.driver.secured(kHost, true);
  CHECK(!r.state().linkUsable);
  CHECK_EQ(r.driver.count(Call::Disconnect), 1u);
  CHECK_EQ(r.driver.count(Call::AdvertiseOpen), 1u);
}

TEST("forget removes the bond only and keeps settings") {
  BleRig r;
  r.pairToMain();
  r.controller->changeLocale("en");
  const auto record = r.settings.record;
  const int writes = r.settings.writes;

  r.controller->operatorForgetHost(false);  // not confirmed: nothing happens
  CHECK(r.bonds.bonded().has_value());
  CHECK_EQ(r.driver.count(Call::DeleteBond), 0u);

  r.controller->operatorForgetHost(true);
  CHECK(r.state().phase == Phase::NoBond);
  CHECK(!r.bonds.bonded());
  CHECK_EQ(r.driver.count(Call::Disconnect), 1u);
  CHECK(!r.driver.advertising);
  CHECK(r.settings.record == record);  // locale and display settings survive
  CHECK_EQ(r.settings.writes, writes);
  CHECK_EQ(r.state().settings.locale, std::string("en"));

  r.driver.disconnected();  // the stack confirms later: no link loss, no reconnect
  CHECK(r.state().phase == Phase::NoBond);
  CHECK(!r.driver.advertising);
  r.driver.connected();
  r.driver.secured(kHost, false);  // the old host is now unknown
  CHECK(r.state().phase == Phase::NoBond);
  CHECK_EQ(r.sentCount(), 1u);  // only the original neutral report
}

TEST("forget while disconnected also leaves no advertising behind") {
  BleRig r;
  r.pairToMain();
  r.driver.disconnected();
  CHECK(r.driver.advertising);
  r.controller->operatorForgetHost(true);
  CHECK(!r.driver.advertising);
  CHECK(!r.bonds.bonded());
  CHECK(r.state().phase == Phase::NoBond);
}

TEST("link loss starts restricted advertising at once, never open advertising") {
  BleRig r;
  r.pairToArmed();
  r.driver.disconnected();
  CHECK(r.state().phase == Phase::Main);
  CHECK(!r.state().armed);
  CHECK(!r.state().linkUsable);
  CHECK(r.driver.advertising);
  CHECK(r.driver.calls.back() == Call::AdvertiseBonded);
  CHECK_EQ(r.driver.count(Call::AdvertiseOpen), 1u);
}

TEST("reconnect backoff is 1, 2, 4, 8 s and then gives up until the operator retries") {
  BleRig r;
  r.pairToMain();
  r.driver.disconnected();
  CHECK_EQ(r.driver.count(Call::AdvertiseBonded), 1u);

  const std::array<std::uint64_t, 4> waits = {1000, 2000, 4000, 8000};
  std::size_t expected = 1;
  for (const std::uint64_t wait : waits) {
    r.driver.advertisingEnded();
    r.advance(wait - 1);
    r.tick();
    CHECK_EQ(r.driver.count(Call::AdvertiseBonded), expected);  // not yet
    r.advance(1);
    r.tick();
    CHECK_EQ(r.driver.count(Call::AdvertiseBonded), ++expected);
  }
  r.driver.advertisingEnded();  // the fifth failure
  CHECK(r.state().phase == Phase::LinkLost);
  r.advance(60000);
  r.tick();
  CHECK_EQ(r.driver.count(Call::AdvertiseBonded), expected);  // gave up
  CHECK(!r.driver.advertising);

  r.controller->operatorRetryLink();
  CHECK(r.state().phase == Phase::Reconnecting);
  CHECK_EQ(r.driver.count(Call::AdvertiseBonded), expected + 1);
  CHECK_EQ(r.driver.count(Call::AdvertiseOpen), 1u);
  r.reconnectToVerify();
  CHECK(r.state().phase == Phase::VerifyPwa);
}

TEST("a failed reconnect attempt backs off and a good one resets the backoff") {
  BleRig r;
  r.pairToMain();
  r.driver.disconnected();
  r.driver.connected();
  r.driver.securityFailed();
  r.driver.disconnected();
  CHECK_EQ(r.driver.count(Call::AdvertiseBonded), 1u);  // waits 1 s
  r.advance(1000);
  r.tick();
  CHECK_EQ(r.driver.count(Call::AdvertiseBonded), 2u);
  r.reconnectToVerify();
  CHECK(r.state().linkUsable);

  r.driver.disconnected();  // a later loss starts again from the first step
  r.driver.advertisingEnded();
  r.advance(1000);
  r.tick();
  CHECK(r.driver.advertising);
}

// --- link loss around reports -----------------------------------------------

TEST("disconnect before the down report: nothing is sent, nothing queued") {
  BleRig r;
  r.pairToArmed();
  r.driver.disconnected();
  const std::size_t sent = r.sentCount();
  r.tap(Target::ButtonAPlus);  // disarmed and unusable
  CHECK_EQ(r.sentCount(), sent);

  Bare b;  // and at the adapter: a report that arrives after the loss is refused, not held
  b.driver.emit(firmware::DriverEvent::Kind::Ready);
  b.transport.startReconnect("peer-1");
  b.transport.submitReport(3, 11, ports::ReportStage::Down, hid_v2::kFixtures[0].downReport);
  CHECK_EQ(b.count(TKind::ReportRejected), 1u);
  CHECK_EQ(b.events.back().epoch, 3u);
  CHECK_EQ(b.events.back().attemptId, 11u);
  CHECK(b.driver.sent.empty());
}

TEST("disconnect between down and up: no release is retried, outcome is uncertain, no replay") {
  BleRig r;
  r.pairToArmed();
  r.tap(Target::ButtonAPlus);
  CHECK_EQ(r.downReports(), 1u);
  r.driver.ackLast();  // down accepted
  CHECK(r.state().busy);

  r.driver.disconnected();
  CHECK(!r.state().busy);
  CHECK(!r.state().armed);
  CHECK(r.state().uncertain);
  CHECK(r.state().feedback == Feedback::Uncertain);
  const std::size_t sent = r.sentCount();
  r.advance(40);
  r.tick();
  CHECK_EQ(r.sentCount(), sent);  // the release is not queued for later

  r.driver.advertisingEnded();
  r.advance(1000);
  r.tick();
  r.reconnectToVerify();
  CHECK_EQ(r.sentCount(), sent + 1);
  CHECK(r.lastIsNeutral());  // neutral first after reconnect
  CHECK_EQ(r.downReports(), 1u);  // the old down report is never sent again
  CHECK(!r.state().armed);
  CHECK(r.state().uncertain);  // still shown until the operator checks
}

TEST("disconnect during the down report: uncertain, a late result is ignored") {
  BleRig r;
  r.pairToArmed();
  r.tap(Target::ButtonBPlus);
  const std::uint32_t token = r.driver.sent.back().token;
  r.driver.disconnected();
  CHECK(r.state().uncertain);
  CHECK(!r.state().busy);
  r.driver.reportResult(token, true);  // the stack reports late
  CHECK(r.state().feedback == Feedback::Uncertain);
  CHECK_EQ(r.downReports(), 1u);
  CHECK(!r.state().armed);
}

TEST("disconnect during the release: uncertain, a late result is ignored") {
  BleRig r;
  r.pairToArmed();
  r.tap(Target::ButtonAMinus);
  r.driver.ackLast();
  r.advance(40);
  r.tick();
  CHECK(r.lastIsNeutral());  // the release is in flight
  const std::uint32_t token = r.driver.sent.back().token;
  r.driver.disconnected();
  CHECK(r.state().uncertain);
  r.driver.reportResult(token, true);
  CHECK(r.state().feedback == Feedback::Uncertain);
  CHECK(!r.state().armed);
  CHECK(r.state().phase == Phase::Main);
}

TEST("the local link refusing the down report is a plain not-sent, never retried") {
  BleRig r;
  r.pairToArmed();
  r.tap(Target::ButtonAPlus);
  r.driver.ackLast(false);
  CHECK(r.state().feedback == Feedback::NotSent);
  CHECK(!r.state().armed);
  CHECK(!r.state().busy);
  r.advance(500);
  r.tick();
  CHECK_EQ(r.downReports(), 1u);
}

TEST("the local link refusing the release is uncertain and only a neutral release follows") {
  BleRig r;
  r.pairToArmed();
  r.tap(Target::ButtonAPlus);
  r.driver.ackLast();
  r.advance(40);
  r.tick();
  r.driver.ackLast(false);
  CHECK(r.state().uncertain);
  CHECK(!r.state().armed);
  CHECK(r.lastIsNeutral());  // one best-effort neutral, never the down report again
  CHECK_EQ(r.downReports(), 1u);
}

TEST("a second report while one is in flight is refused, never queued") {
  Bare b;
  b.driver.emit(firmware::DriverEvent::Kind::Ready);
  b.transport.startPairing(1, 1000);
  b.driver.connected();
  b.driver.secured("peer-1", true);
  b.transport.submitReport(1, 1, ports::ReportStage::Neutral, hid_v2::kNeutralReleaseReport);
  b.transport.submitReport(1, 2, ports::ReportStage::Down, hid_v2::kFixtures[0].downReport);
  CHECK_EQ(b.driver.sent.size(), 1u);
  CHECK_EQ(b.count(TKind::ReportRejected), 1u);
  b.driver.ackLast();
  CHECK_EQ(b.driver.sent.size(), 1u);  // the refused one did not appear afterwards
  CHECK_EQ(b.count(TKind::ReportAccepted), 1u);
}

TEST("commanded disconnect after a failed neutral does not look like a link loss twice") {
  BleRig r;
  r.boot();
  r.controller->operatorStartPairing();
  r.driver.connected();
  r.driver.secured(kHost, true);
  r.driver.ackLast(false);  // the neutral report is refused
  CHECK(r.state().phase == Phase::LinkLost);
  CHECK_EQ(r.driver.count(Call::Disconnect), 1u);
  r.driver.disconnected();
  CHECK(r.state().phase == Phase::LinkLost);
  CHECK(!r.driver.advertising);  // nothing restarts without the operator

  r.controller->operatorRetryLink();
  CHECK(r.driver.advertising);
  r.reconnectToVerify();
  CHECK(r.state().phase == Phase::VerifyPwa);
}

// --- bond stored at authentication, usable only at subscribe ------------------

TEST("window ends between authentication and subscribe: no orphan bond, next pairing allowed") {
  BleRig r;
  r.boot();
  r.controller->operatorStartPairing();
  r.driver.connected();
  r.driver.authenticated(kHost);  // the stack stored the bond; the host has not subscribed yet
  CHECK(r.bonds.bonded().has_value());
  r.advance(r.windowMs());
  r.tick();
  CHECK(r.state().phase == Phase::PairTimeout);
  CHECK(!r.bonds.bonded().has_value());
  CHECK_EQ(r.sentCount(), 0u);
  r.driver.disconnected();  // the stack confirms the drop

  r.controller->operatorStartPairing();  // an orphan bond would block this
  CHECK(r.state().phase == Phase::Pairing);
  CHECK_EQ(r.driver.count(Call::AdvertiseOpen), 2u);

  r.reboot();  // and nothing reconnects to a host the controller never accepted
  CHECK(r.state().phase == Phase::NoBond);
}

TEST("cancel between authentication and subscribe leaves no bond") {
  BleRig r;
  r.boot();
  r.controller->operatorStartPairing();
  r.driver.connected();
  r.driver.authenticated(kHost);
  r.controller->operatorCancelPairing();
  CHECK(r.state().phase == Phase::NoBond);
  CHECK(!r.bonds.bonded().has_value());
  r.driver.disconnected();
  r.controller->operatorStartPairing();
  CHECK(r.state().phase == Phase::Pairing);
  r.reboot();
  CHECK(r.state().phase == Phase::NoBond);
}

TEST("link drop between authentication and subscribe leaves no bond and the window stays usable") {
  BleRig r;
  r.boot();
  r.controller->operatorStartPairing();
  r.driver.connected();
  r.driver.authenticated(kHost);
  r.driver.disconnected();
  CHECK(!r.bonds.bonded().has_value());
  CHECK(r.state().phase == Phase::Pairing);
  CHECK_EQ(r.driver.count(Call::AdvertiseOpen), 2u);  // advertising resumed inside the window

  r.driver.connected();
  r.driver.secured(kHost, true);  // the host tries again and completes
  CHECK(r.state().phase == Phase::Paired);
  CHECK(r.bonds.bonded() == std::optional<ports::PeerId>(kHost));
}

TEST("a bond made and subscribed in time is kept") {
  BleRig r;
  r.boot();
  r.controller->operatorStartPairing();
  r.driver.connected();
  r.driver.authenticated(kHost);
  r.driver.subscribed(kHost, true);
  r.driver.ackLast();
  CHECK(r.state().phase == Phase::VerifyPwa);
  r.advance(r.windowMs());
  r.tick();
  CHECK(r.bonds.bonded() == std::optional<ports::PeerId>(kHost));
  CHECK_EQ(r.driver.deletedPeers.size(), 0u);
}

TEST("a bond the stack names differently than the authentication is refused and purged") {
  BleRig r;
  r.boot();
  r.controller->operatorStartPairing();
  r.driver.connected();
  r.driver.bond = "peer-from-bond-list";  // stored under another id than the host reports
  r.driver.subscribed(kHost, true);
  CHECK(r.state().phase == Phase::PairFailed);  // the controller's bond check fails: fail safe
  CHECK(!r.bonds.bonded().has_value());         // and no bond is left behind
  CHECK_EQ(r.sentCount(), 0u);
}

// --- security deadline on reconnect -----------------------------------------

TEST("an unknown central that connects and never secures is dropped, then backs off") {
  BleRig r;
  r.pairToMain();
  r.driver.disconnected();  // restricted advertising on
  r.driver.connected();     // identity unknown before encryption; it never secures
  r.advance(BleHidTransportDeadline() - 1);
  r.tick();
  CHECK_EQ(r.driver.count(Call::Disconnect), 0u);
  r.advance(1);
  r.tick();
  CHECK_EQ(r.driver.count(Call::Disconnect), 1u);
  CHECK_EQ(r.driver.count(Call::AdvertiseBonded), 1u);  // waits 1 s, no instant re-advertise
  r.driver.disconnected();
  r.advance(999);
  r.tick();
  CHECK_EQ(r.driver.count(Call::AdvertiseBonded), 1u);
  r.advance(1);
  r.tick();
  CHECK_EQ(r.driver.count(Call::AdvertiseBonded), 2u);
}

TEST("holding the radio without securing ends in E-HID01 after the bounded backoff") {
  BleRig r;
  r.pairToMain();
  r.driver.disconnected();
  for (const std::uint64_t wait : {1000u, 2000u, 4000u, 8000u}) {
    r.driver.connected();
    r.advance(BleHidTransportDeadline());
    r.tick();
    r.driver.disconnected();
    r.advance(wait);
    r.tick();
    CHECK(r.driver.advertising);
  }
  r.driver.connected();
  r.advance(BleHidTransportDeadline());
  r.tick();
  CHECK(r.state().phase == Phase::LinkLost);
}

TEST("a bonded host that connects but never subscribes is dropped the same way") {
  BleRig r;
  r.pairToMain();
  r.driver.disconnected();
  r.driver.connected();
  r.driver.authenticated(kHost, false);  // encrypted with the stored key, but no subscribe follows
  r.advance(BleHidTransportDeadline());
  r.tick();
  CHECK_EQ(r.driver.count(Call::Disconnect), 1u);
  CHECK(!r.state().linkUsable);
  CHECK(r.bonds.bonded().has_value());  // the bond itself is not touched
}

TEST("securing in time cancels the deadline; the pairing window has no such deadline") {
  BleRig r;
  r.pairToMain();
  r.driver.disconnected();
  r.driver.connected();
  r.advance(BleHidTransportDeadline() - 1000);
  r.tick();
  r.driver.secured(kHost, false);
  r.driver.ackLast();
  r.advance(60000);
  r.tick();
  CHECK_EQ(r.driver.count(Call::Disconnect), 0u);

  BleRig p;
  p.boot();
  p.controller->operatorStartPairing();
  p.driver.connected();  // the person is still answering the iPad prompt
  p.advance(60000);
  p.tick();
  CHECK_EQ(p.driver.count(Call::Disconnect), 0u);
  CHECK(p.state().phase == Phase::Pairing);
}

// --- in-flight report timeout -------------------------------------------------

TEST("a report the driver never answers is rejected after the timeout and never retried") {
  Bare b;
  b.driver.emit(firmware::DriverEvent::Kind::Ready);
  b.transport.startPairing(1, 100000);
  b.driver.connected();
  b.driver.secured("peer-1", true);
  b.transport.submitReport(1, 1, ports::ReportStage::Neutral, hid_v2::kNeutralReleaseReport);
  b.driver.ackLast();
  b.transport.submitReport(1, 2, ports::ReportStage::Down, hid_v2::kFixtures[0].downReport);
  const std::uint32_t stuck = b.driver.sent.back().token;

  b.clock.advance(firmware::BleHidTransport::kReportTimeoutMs - 1);
  b.transport.tick();
  CHECK_EQ(b.count(TKind::ReportRejected), 0u);
  b.clock.advance(1);
  b.transport.tick();
  CHECK_EQ(b.count(TKind::ReportRejected), 1u);
  CHECK_EQ(b.events.back().epoch, 1u);
  CHECK_EQ(b.events.back().attemptId, 2u);
  CHECK(b.events.back().stage == ports::ReportStage::Down);

  b.driver.reportResult(stuck, true);  // the late answer is stale
  CHECK_EQ(b.count(TKind::ReportAccepted), 1u);  // only the neutral report
  CHECK_EQ(b.driver.sent.size(), 2u);            // nothing was resent
  b.transport.submitReport(1, 3, ports::ReportStage::Neutral, hid_v2::kNeutralReleaseReport);
  CHECK_EQ(b.driver.sent.size(), 3u);  // and the adapter is free again
}

// --- trace -------------------------------------------------------------------

TEST("trace lines carry stage and bytes only") {
  BleRig r;
  r.pairToArmed();
  r.trace.clear();
  r.tap(Target::ButtonAPlus);
  r.driver.ackLast();
  r.advance(40);
  r.tick();
  CHECK_EQ(r.trace.size(), 2u);
  CHECK_EQ(r.trace[0], std::string("report down 00 00 04 00 00 00 00 00"));
  CHECK_EQ(r.trace[1], std::string("report up 00 00 00 00 00 00 00 00"));
  for (const auto& line : r.trace) {
    CHECK(line.find(kHost) == std::string::npos);
  }
}

TEST_MAIN()
