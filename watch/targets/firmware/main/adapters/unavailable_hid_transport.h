#pragma once

#include <functional>

#include "adapters/boot_sequence.h"
#include "adapters/fault_codes.h"
#include "ports/hid_transport.h"

namespace padel::firmware {

// Stand-in until the BLE stack lands. initialize() succeeds so the controller reaches
// NoBond (pair screen); pairing fails at once with E-HID00 and opens no radio. Everything
// else is a counted no-op: with no bond and no link, nothing else can legitimately arrive.
class UnavailableHidTransport : public ports::HidTransport, public BootTransport {
 public:
  using Sink = std::function<void(const ports::TransportEvent&)>;

  explicit UnavailableHidTransport(Sink sink) : sink_(std::move(sink)) {}

  void failInit(const char* code) override { initFailure_ = code; }

  void initialize() override {
    ports::TransportEvent e;
    if (initFailure_) {
      e.kind = ports::TransportEvent::Kind::InitFailed;
      e.code = initFailure_;
    } else {
      ++initializeCalls_;
      e.kind = ports::TransportEvent::Kind::Initialized;
    }
    emit(e);
  }
  void startPairing(std::uint32_t pairingId, std::uint32_t) override {
    ports::TransportEvent e;
    e.kind = ports::TransportEvent::Kind::PairingFailed;
    e.pairingId = pairingId;
    e.code = fault::kHidUnavailable;
    emit(e);
  }
  void cancelPairing() override { ++noops_; }
  void startReconnect(const ports::PeerId&) override { ++noops_; }
  void rejectPeer(const ports::PeerId&) override { ++noops_; }
  void disconnect() override { ++noops_; }
  void forgetPeer(const ports::PeerId&) override { ++noops_; }
  void submitReport(std::uint32_t, std::uint32_t, ports::ReportStage, const hid_v2::Report&) override {
    ++noops_;
  }

  // Times the link actually came up (never after failInit).
  int initializeCalls() const { return initializeCalls_; }
  int noopCalls() const { return noops_; }

 private:
  void emit(const ports::TransportEvent& e) {
    if (sink_) {
      sink_(e);
    }
  }

  Sink sink_;
  const char* initFailure_ = nullptr;
  int initializeCalls_ = 0;
  int noops_ = 0;
};

}  // namespace padel::firmware
