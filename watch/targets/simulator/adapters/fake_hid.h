#pragma once

#include <functional>
#include <vector>

#include "ports/hid_transport.h"

namespace padel::sim {

// One call the controller made to the link, in order.
struct FakeHidCall {
  enum class Kind {
    Initialize,
    StartPairing,
    CancelPairing,
    StartReconnect,
    RejectPeer,
    Disconnect,
    ForgetPeer,
    Submit,
  };
  Kind kind = Kind::Initialize;
  std::uint32_t windowMs = 0;
  std::uint32_t pairingId = 0;
  ports::PeerId peer;
  std::uint32_t epoch = 0;
  std::uint32_t attemptId = 0;
  ports::ReportStage stage = ports::ReportStage::Down;
  hid_v2::Report report{};
};

// Mock HID link. It never produces a result by itself unless `autoAccept` is set; tests
// and the simulator controls inject TransportEvents. It does not emit OS key events.
class FakeHidTransport : public ports::HidTransport {
 public:
  using Sink = std::function<void(const ports::TransportEvent&)>;

  void initialize() override { record(of(FakeHidCall::Kind::Initialize)); }
  void startPairing(std::uint32_t pairingId, std::uint32_t windowMs) override {
    FakeHidCall call = of(FakeHidCall::Kind::StartPairing);
    call.pairingId = pairingId;
    lastPairingId_ = pairingId;
    call.windowMs = windowMs;
    record(call);
  }
  void cancelPairing() override { record(of(FakeHidCall::Kind::CancelPairing)); }
  void startReconnect(const ports::PeerId& peer) override { recordPeer(FakeHidCall::Kind::StartReconnect, peer); }
  void rejectPeer(const ports::PeerId& peer) override { recordPeer(FakeHidCall::Kind::RejectPeer, peer); }
  void disconnect() override { record(of(FakeHidCall::Kind::Disconnect)); }
  void forgetPeer(const ports::PeerId& peer) override { recordPeer(FakeHidCall::Kind::ForgetPeer, peer); }
  void submitReport(std::uint32_t epoch, std::uint32_t attemptId, ports::ReportStage stage,
                    const hid_v2::Report& report) override {
    FakeHidCall call = of(FakeHidCall::Kind::Submit);
    call.epoch = epoch;
    call.attemptId = attemptId;
    call.stage = stage;
    call.report = report;
    record(call);
    if (autoAccept && sink_) {
      ports::TransportEvent event;
      event.kind = ports::TransportEvent::Kind::ReportAccepted;
      event.epoch = epoch;
      event.attemptId = attemptId;
      event.stage = stage;
      sink_(event);
    }
  }

  void setSink(Sink sink) { sink_ = std::move(sink); }
  const std::vector<FakeHidCall>& calls() const { return calls_; }
  void clearCalls() { calls_.clear(); }

  std::vector<FakeHidCall> submissions() const {
    std::vector<FakeHidCall> out;
    for (const auto& call : calls_) {
      if (call.kind == FakeHidCall::Kind::Submit) {
        out.push_back(call);
      }
    }
    return out;
  }
  // Id of the most recent pairing window the controller opened (0 if none); survives clearCalls().
  std::uint32_t lastPairingId() const { return lastPairingId_; }
  std::size_t count(FakeHidCall::Kind kind) const {
    std::size_t n = 0;
    for (const auto& call : calls_) {
      n += call.kind == kind ? 1 : 0;
    }
    return n;
  }

  bool autoAccept = false;

 private:
  static FakeHidCall of(FakeHidCall::Kind kind) {
    FakeHidCall call;
    call.kind = kind;
    return call;
  }
  void record(const FakeHidCall& call) { calls_.push_back(call); }
  void recordPeer(FakeHidCall::Kind kind, const ports::PeerId& peer) {
    FakeHidCall call = of(kind);
    call.peer = peer;
    record(call);
  }

  std::uint32_t lastPairingId_ = 0;
  std::vector<FakeHidCall> calls_;
  Sink sink_;
};

}  // namespace padel::sim
