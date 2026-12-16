#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "adapters/ble_hid_driver.h"

namespace padel::testing {

// Records every command; results come only from the test, like a radio that answers when
// it chooses to. The bond lives here the way the stack would keep it across a reboot.
class FakeBleHidDriver : public firmware::BleHidDriver {
 public:
  using Sink = std::function<void(const firmware::DriverEvent&)>;
  enum class Call { Initialize, AdvertiseOpen, AdvertiseBonded, StopAdvertising, Disconnect, DeleteBond, Send };

  struct Sent {
    std::uint32_t token;
    hid_v2::Report report;
  };

  void setSink(Sink sink) { sink_ = std::move(sink); }
  bool readyOnInitialize = true;

  void initialize() override {
    calls.push_back(Call::Initialize);
    if (readyOnInitialize) {
      emit(firmware::DriverEvent::Kind::Ready);
    }
  }
  void startAdvertising(firmware::AdvertisingMode mode) override {
    calls.push_back(mode == firmware::AdvertisingMode::Open ? Call::AdvertiseOpen : Call::AdvertiseBonded);
    advertising = true;
  }
  void stopAdvertising() override {
    calls.push_back(Call::StopAdvertising);
    advertising = false;
  }
  void disconnect() override { calls.push_back(Call::Disconnect); }
  void deleteBond(const ports::PeerId& peer) override {
    calls.push_back(Call::DeleteBond);
    deletedPeers.push_back(peer);
    if (bond && *bond == peer) {
      bond.reset();
    }
  }
  std::optional<ports::PeerId> bondedPeer() const override { return bond; }
  void sendReport(std::uint32_t token, const hid_v2::Report& report) override {
    calls.push_back(Call::Send);
    sent.push_back({token, report});
  }

  // --- test controls ---
  void emit(firmware::DriverEvent::Kind kind) {
    firmware::DriverEvent e;
    e.kind = kind;
    deliver(e);
  }
  void connected(const ports::PeerId& peer = {}) {
    firmware::DriverEvent e;
    e.kind = firmware::DriverEvent::Kind::Connected;
    e.peer = peer;
    advertising = false;
    deliver(e);
  }
  // The real stack stores the bond when authentication completes, and the driver posts Secured
  // only later, on the host's first encrypted subscribe. Tests can stage the two separately.
  // `newBond` mirrors the driver's `!hadBondAtConnect`: a new bond exists only when none did, so
  // the fake keeps one bond and never replaces it.
  void authenticated(const ports::PeerId& peer, bool newBond = true, bool supported = true) {
    if (newBond && supported && !bond) {
      bond = peer;
    }
  }
  void subscribed(const ports::PeerId& peer, bool newBond, bool supported = true) {
    firmware::DriverEvent e;
    e.kind = firmware::DriverEvent::Kind::Secured;
    e.peer = peer;
    e.newBond = newBond;
    e.supported = supported;
    advertising = false;
    deliver(e);
  }
  // Authentication and subscribe back to back (the common case).
  void secured(const ports::PeerId& peer, bool newBond, bool supported = true) {
    authenticated(peer, newBond, supported);
    subscribed(peer, newBond, supported);
  }
  void disconnected() { emit(firmware::DriverEvent::Kind::Disconnected); }
  void securityFailed() { emit(firmware::DriverEvent::Kind::SecurityFailed); }
  void advertisingEnded() {
    advertising = false;
    emit(firmware::DriverEvent::Kind::AdvertisingEnded);
  }
  void reportResult(std::uint32_t token, bool ok) {
    firmware::DriverEvent e;
    e.kind = firmware::DriverEvent::Kind::ReportResult;
    e.token = token;
    e.ok = ok;
    deliver(e);
  }
  // The result for the report sent last.
  void ackLast(bool ok = true) { reportResult(sent.back().token, ok); }

  std::size_t count(Call call) const {
    std::size_t n = 0;
    for (const Call c : calls) {
      n += c == call ? 1 : 0;
    }
    return n;
  }

  std::vector<Call> calls;
  std::vector<Sent> sent;
  std::vector<ports::PeerId> deletedPeers;
  std::optional<ports::PeerId> bond;
  bool advertising = false;

 private:
  void deliver(const firmware::DriverEvent& e) {
    if (sink_) {
      sink_(e);
    }
  }

  Sink sink_;
};

}  // namespace padel::testing
