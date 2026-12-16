#pragma once

#include <vector>

#include "adapters/fake_hid.h"
#include "adapters/manual_clock.h"
#include "adapters/memory_bond_store.h"
#include "adapters/memory_settings_store.h"
#include "adapters/recording_display_power.h"
#include "application/remote_controller.h"
#include "support/test.h"

namespace padel::testing {

using application::DisplayEvent;
using application::PointerEvent;
using core::Feedback;
using core::Phase;
using core::Target;
using ports::PeerSupport;
using ports::ReportStage;
using ports::TransportEvent;
using sim::FakeHidCall;

inline const char* const kPeer = "peer-ipad-1";

inline TransportEvent event(TransportEvent::Kind kind) {
  TransportEvent e;
  e.kind = kind;
  return e;
}

inline TransportEvent peerEvent(TransportEvent::Kind kind, const char* peer,
                                PeerSupport support = PeerSupport::Supported) {
  TransportEvent e = event(kind);
  e.peer = peer;
  e.support = support;
  return e;
}

// Controller wired to fake clock, fake link and in-memory bond.
struct Harness {
  sim::ManualClock clock;
  sim::MemoryBondStore bonds;
  sim::MemorySettingsStore settings;
  sim::RecordingDisplayPower power;
  sim::FakeHidTransport hid;
  application::RemoteController controller;
  int nextPointer = 1;

  Harness() : controller(clock, hid, bonds, settings, power, application::RemoteControllerConfig::fromDesignTokens()) {
    hid.setSink([this](const TransportEvent& e) { controller.onTransport(e); });
  }

  const core::RemoteState& state() const { return controller.state(); }

  // Pairing results for the window the controller opened last (or for an explicit window id).
  void pairingSucceeds(const char* peer = kPeer, PeerSupport support = PeerSupport::Supported) {
    pairingSucceedsFor(hid.lastPairingId(), peer, support);
  }
  void pairingSucceedsFor(std::uint32_t pairingId, const char* peer = kPeer,
                          PeerSupport support = PeerSupport::Supported) {
    TransportEvent e = peerEvent(TransportEvent::Kind::PairingSucceeded, peer, support);
    e.pairingId = pairingId;
    controller.onTransport(e);
  }
  void pairingFails() { pairingFailsFor(hid.lastPairingId()); }
  void pairingFailsFor(std::uint32_t pairingId) {
    TransportEvent e = event(TransportEvent::Kind::PairingFailed);
    e.pairingId = pairingId;
    controller.onTransport(e);
  }

  // Accept or reject a submitted report, like the local link would.
  void accept(const FakeHidCall& call) { respond(TransportEvent::Kind::ReportAccepted, call); }
  void reject(const FakeHidCall& call) { respond(TransportEvent::Kind::ReportRejected, call); }
  void respond(TransportEvent::Kind kind, const FakeHidCall& call) {
    TransportEvent e = event(kind);
    e.epoch = call.epoch;
    e.attemptId = call.attemptId;
    e.stage = call.stage;
    controller.onTransport(e);
  }
  FakeHidCall lastSubmit() const {
    const auto subs = hid.submissions();
    return subs.back();
  }

  void boot() {
    controller.start();
    controller.onTransport(event(TransportEvent::Kind::Initialized));
  }

  // Full pairing flow to the operator verification prompt.
  void pairToVerify() {
    boot();
    controller.operatorStartPairing();
    pairingSucceeds();
    accept(lastSubmit());
  }
  void pairToMain() {
    pairToVerify();
    controller.operatorConfirmPwa();
  }
  // Reconnect of the bonded host up to the operator prompt.
  void reconnectToVerify() {
    controller.onTransport(peerEvent(TransportEvent::Kind::LinkUp, kPeer));
    accept(lastSubmit());
  }

  void down(Target target, int id) { controller.onPointer({PointerEvent::Kind::Down, id, target}); }
  void move(Target target, int id) { controller.onPointer({PointerEvent::Kind::Move, id, target}); }
  void up(Target target, int id) { controller.onPointer({PointerEvent::Kind::Up, id, target}); }

  void hold(Target target, std::uint64_t ms, int id = 1) {
    down(target, id);
    clock.advance(ms);
    up(target, id);
  }
  void tap(Target target, int id = 1) { hold(target, 30, id); }
  void arm() { hold(Target::UnlockBar, 900); }
  void pairToArmed() {
    pairToMain();
    arm();
  }

  void linkDown() {
    TransportEvent e = event(TransportEvent::Kind::LinkDown);
    e.epoch = state().epoch;
    controller.onTransport(e);
  }

  // Link gave up, tagged with the epoch it belongs to (default: the current one).
  void linkError(int epochDelta = 0) {
    TransportEvent e = event(TransportEvent::Kind::LinkError);
    e.epoch = static_cast<std::uint32_t>(static_cast<int>(state().epoch) + epochDelta);
    controller.onTransport(e);
  }

  // One complete local attempt, returned submissions are [down, up].
  std::vector<FakeHidCall> sendAction(Target target) {
    hid.clearCalls();
    tap(target);
    accept(lastSubmit());  // down
    clock.advance(40);
    controller.tick();
    accept(lastSubmit());  // release
    return hid.submissions();
  }

  static std::size_t downCount(const std::vector<FakeHidCall>& calls) {
    std::size_t n = 0;
    for (const auto& c : calls) {
      n += (c.kind == FakeHidCall::Kind::Submit && c.stage == ReportStage::Down) ? 1 : 0;
    }
    return n;
  }
};

}  // namespace padel::testing
