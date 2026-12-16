#pragma once

#include <chrono>
#include <functional>
#include <string>

#include "adapters/fake_hid.h"
#include "adapters/memory_bond_store.h"
#include "adapters/memory_settings_store.h"
#include "adapters/recording_display_power.h"
#include "application/remote_controller.h"
#include "ports/clock.h"

namespace padel::sim {

// Fake time until thawed, then the host monotonic clock continues from where the fake
// clock stopped. Fixture scripts run frozen; interactive use thaws.
class SimClock : public ports::Clock {
 public:
  std::uint64_t nowMs() const override {
    return frozen_ ? baseMs_ : baseMs_ + hostMs() - thawedAtHostMs_;
  }
  void advance(std::uint64_t ms) { baseMs_ += frozen_ ? ms : 0; }
  void set(std::uint64_t ms) { baseMs_ = ms; }
  void skip(std::uint64_t ms) { baseMs_ += ms; }  // jump ahead, also while the clock runs
  void thaw() {
    if (frozen_) {
      thawedAtHostMs_ = hostMs();
      frozen_ = false;
    }
  }
  bool frozen() const { return frozen_; }

 private:
  static std::uint64_t hostMs() {
    using namespace std::chrono;
    return static_cast<std::uint64_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
  }
  bool frozen_ = true;
  std::uint64_t baseMs_ = 1000;
  std::uint64_t thawedAtHostMs_ = 0;
};

// Controller wired to the fake link, an in-memory bond and a sim clock. The mock link
// controls below are simulator-only: they stand in for what a real HID link would say.
// Nothing here models a score or an acknowledgement.
class SimWorld {
 public:
  SimWorld();

  SimClock clock;
  MemoryBondStore bonds;
  MemorySettingsStore settings;
  RecordingDisplayPower power;
  FakeHidTransport hid;
  application::RemoteController controller;

  static constexpr const char* kPeer = "peer-ipad-1";  // opaque handle, never a full address

  // Local intent / report stage / local outcome lines, one per call. No credentials,
  // no peer address, no score, no acknowledgement.
  void setLog(std::function<void(const std::string&)> log) { log_ = std::move(log); }

  void initOk();
  void initFail(const std::string& code);
  void pairingSucceeds(bool unsupportedPeer = false);
  void pairingFails();
  void linkUp();
  void linkDown();
  void linkError();
  void acceptLast();
  void rejectLast();
  void setAutoAccept(bool on) { hid.autoAccept = on; }

 private:
  void post(ports::TransportEvent::Kind kind);
  void logEvent(const application::LogEvent& event);

  std::function<void(const std::string&)> log_;
};

}  // namespace padel::sim
