#pragma once

#include <memory>
#include <string>
#include <vector>

#include "adapters/ble_hid_transport.h"
#include "adapters/driver_bond_store.h"
#include "adapters/manual_clock.h"
#include "adapters/memory_settings_store.h"
#include "adapters/recording_display_power.h"
#include "application/remote_controller.h"
#include "fake_ble_hid_driver.h"

namespace padel::testing {

inline const char* const kHost = "peer-ipad-1";
inline const char* const kOtherHost = "peer-other-9";

// The real controller over the real transport adapter over a fake radio. A reboot rebuilds
// the controller and the adapter and keeps the radio's bond and the settings, like flash does.
struct BleRig {
  using Target = core::Target;
  using Pointer = application::PointerEvent;

  sim::ManualClock clock;
  sim::MemorySettingsStore settings;
  sim::RecordingDisplayPower power;
  FakeBleHidDriver driver;
  firmware::DriverBondStore bonds{driver};
  std::vector<std::string> trace;
  std::unique_ptr<firmware::BleHidTransport> transport;
  std::unique_ptr<application::RemoteController> controller;

  BleRig() { build(); }

  void build() {
    transport = std::make_unique<firmware::BleHidTransport>(
        driver, clock, [this](const ports::TransportEvent& e) { controller->onTransport(e); },
        [this](const std::string& line) { trace.push_back(line); });
    controller = std::make_unique<application::RemoteController>(
        clock, *transport, bonds, settings, power, application::RemoteControllerConfig::fromDesignTokens());
    driver.setSink([this](const firmware::DriverEvent& e) { transport->onDriverEvent(e); });
  }
  void reboot() {
    driver.advertising = false;
    build();
    boot();
  }

  const core::RemoteState& state() const { return controller->state(); }
  std::uint32_t windowMs() const { return application::RemoteControllerConfig::fromDesignTokens().pairingWindowMs; }

  void boot() { controller->start(); }
  void tick() {
    controller->tick();
    transport->tick();
  }
  void advance(std::uint64_t ms) { clock.advance(ms); }

  // New pairing to the operator prompt: neutral report accepted by the local link.
  void pairToVerify() {
    boot();
    controller->operatorStartPairing();
    driver.connected();
    driver.secured(kHost, true);
    driver.ackLast();
  }
  void pairToMain() {
    pairToVerify();
    controller->operatorConfirmPwa();
  }
  // Known host reconnects after a link loss or a reboot, up to the operator prompt.
  void reconnectToVerify() {
    driver.connected();
    driver.secured(kHost, false);
    driver.ackLast();
  }

  void down(Target t, int id) { controller->onPointer({Pointer::Kind::Down, id, t}); }
  void up(Target t, int id) { controller->onPointer({Pointer::Kind::Up, id, t}); }
  void hold(Target t, std::uint64_t ms, int id = 1) {
    down(t, id);
    clock.advance(ms);
    up(t, id);
  }
  void tap(Target t) { hold(t, 30); }
  void arm() { hold(Target::UnlockBar, 900); }
  void pairToArmed() {
    pairToMain();
    arm();
  }

  std::size_t sentCount() const { return driver.sent.size(); }
  bool lastIsNeutral() const {
    return !driver.sent.empty() && driver.sent.back().report == hid_v2::kNeutralReleaseReport;
  }
  std::size_t downReports() const {
    std::size_t n = 0;
    for (const auto& s : driver.sent) {
      n += s.report != hid_v2::kNeutralReleaseReport ? 1 : 0;
    }
    return n;
  }
};

}  // namespace padel::testing
