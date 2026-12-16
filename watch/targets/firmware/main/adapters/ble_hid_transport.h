#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>

#include "adapters/ble_hid_driver.h"
#include "adapters/boot_sequence.h"
#include "ports/clock.h"
#include "ports/hid_transport.h"

namespace padel::firmware {

// "report down 00 00 04 00 00 00 00 00": stage and bytes only. Never an address, key or
// passkey, so it is safe in the serial log.
std::string formatReportTrace(ports::ReportStage stage, const hid_v2::Report& report);

// HidTransport over a BleHidDriver. All policy lives here, with no ESP-IDF include:
// - open advertising only inside the pairing window; a bonded-only restricted advertising
//   for known-host reconnect, retried after 1, 2, 4 and 8 s and then given up (LinkError);
// - a host the bond does not name is disconnected and never reported as a link;
// - at most one report in flight: another is rejected at once, never queued, and a link
//   loss drops the in-flight report without a retry (the controller shows it as uncertain);
// - every result echoes the epoch and attempt of its command, so late ones are stale.
//
// One owner task calls everything here, including onDriverEvent and tick(). The sink is
// called with this object already consistent, so it may call back into any command.
class BleHidTransport : public ports::HidTransport, public BootTransport {
 public:
  using Sink = std::function<void(const ports::TransportEvent&)>;
  using Trace = std::function<void(const std::string&)>;

  static constexpr std::array<std::uint32_t, 4> kBackoffMs = {1000, 2000, 4000, 8000};
  // A reconnecting central must be encrypted and subscribed within this time of connecting, or
  // it is dropped and counted as a failed attempt (an unknown host, or the bonded host that
  // never re-subscribes, must not hold the radio forever).
  static constexpr std::uint32_t kSecurityDeadlineMs = 5000;
  // An in-flight report the driver never answers is freed after this. It is longer than the
  // controller's own submission watchdog on purpose: the controller decides the outcome
  // (uncertain) first, and the rejection that follows is stale to it. Never retried.
  static constexpr std::uint32_t kReportTimeoutMs = 2500;

  BleHidTransport(BleHidDriver& driver, const ports::Clock& clock, Sink sink, Trace trace = {});

  // BootTransport: after a touch failure the link must not come up.
  void failInit(const char* code) override { initFailure_ = code; }

  void initialize() override;
  void startPairing(std::uint32_t pairingId, std::uint32_t windowMs) override;
  void cancelPairing() override;
  void startReconnect(const ports::PeerId& peer) override;
  void rejectPeer(const ports::PeerId& peer) override;
  void disconnect() override;
  void forgetPeer(const ports::PeerId& peer) override;
  void submitReport(std::uint32_t epoch, std::uint32_t attemptId, ports::ReportStage stage,
                    const hid_v2::Report& report) override;

  void onDriverEvent(const DriverEvent& event);
  // Pairing window end and reconnect backoff. Call from the owner loop.
  void tick();

 private:
  enum class Mode : std::uint8_t { Idle, Pairing, Reconnecting };
  // Candidate: reported to the controller, which has not yet sent its first report.
  enum class Link : std::uint8_t { None, Candidate, Accepted };
  struct Pending {
    std::uint32_t token;
    std::uint32_t epoch;
    std::uint32_t attemptId;
    ports::ReportStage stage;
    std::uint64_t deadlineMs;
  };

  void emit(const ports::TransportEvent& event) const;
  void emitReportResult(const Pending& pending, bool ok) const;
  void emitPairingFailed(std::uint32_t pairingId) const;

  void onConnected(const DriverEvent& event);
  void onSecured(const DriverEvent& event);
  void onSecurityFailed();
  void onDisconnected();
  void onAdvertisingEnded();

  void endPairingWindow(bool purgeOrphanBond = true);
  // A bond the stack stored for a pairing the controller never accepted must not survive it.
  void purgeOrphanBond();
  // Removes the bond a refused host just made. By id, and then whatever bond is left: the stack's
  // id for it is derived on another path, and a mismatch must not leave the bond behind.
  void removeNewBond(const ports::PeerId& peer);
  void dropConnection();  // silent disconnect: the controller never saw this link
  void beginAdvertising();
  void resumeAdvertising();
  void countFailure();
  bool windowOpen() const;

  BleHidDriver& driver_;
  const ports::Clock& clock_;
  Sink sink_;
  Trace trace_;

  const char* initFailure_ = nullptr;
  bool ready_ = false;
  Mode mode_ = Mode::Idle;
  std::uint32_t pairingId_ = 0;
  std::uint64_t windowEndMs_ = 0;
  std::optional<ports::PeerId> reconnectPeer_;
  std::size_t failures_ = 0;
  std::optional<std::uint64_t> retryAtMs_;
  bool advertising_ = false;
  bool connected_ = false;  // a central is connected (secured or not)
  std::optional<std::uint64_t> securityDeadlineMs_;  // reconnect: Connected until Secured
  bool closing_ = false;    // we asked the driver to disconnect: its event is not a link loss
  Link link_ = Link::None;
  ports::PeerId linkPeer_;  // the candidate or accepted host
  bool linkNewBond_ = false;
  // The controller's epoch as far as this adapter can know it: the epoch of the last report
  // it submitted, advanced by one for each link end the controller counts (link loss,
  // commanded disconnect, forget). Used only to stamp LinkDown and LinkError.
  std::uint32_t epoch_ = 0;
  bool epochBumpedByDisconnect_ = false;
  std::optional<Pending> pending_;
  std::uint32_t lastToken_ = 0;
};

}  // namespace padel::firmware
