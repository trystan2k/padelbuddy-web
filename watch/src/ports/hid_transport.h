#pragma once

#include <cstdint>
#include <string>

#include "hid_v2_fixtures.h"
#include "ports/bond_store.h"

namespace padel::ports {

// Which report of one local attempt is being submitted. Neutral is the release
// that follows a down report, or the neutral-before-ready report after (re)connect.
enum class ReportStage : std::uint8_t { Down, Up, Neutral };

enum class PeerSupport : std::uint8_t { Supported, Unsupported };

// Commands the controller sends to the HID link. Every call is non-blocking: the
// result comes back later as a TransportEvent, tagged with the epoch and attempt it
// belongs to. A "ReportAccepted" result means the local link took the report, never
// that the iPad or the PWA acted on it.
class HidTransport {
 public:
  virtual ~HidTransport() = default;
  virtual void initialize() = 0;
  // `pairingId` names this window; every pairing result must echo it back.
  virtual void startPairing(std::uint32_t pairingId, std::uint32_t windowMs) = 0;
  virtual void cancelPairing() = 0;
  // Reconnect only to the known bond; never accept another host.
  virtual void startReconnect(const PeerId& peer) = 0;
  virtual void rejectPeer(const PeerId& peer) = 0;
  virtual void disconnect() = 0;
  virtual void forgetPeer(const PeerId& peer) = 0;
  virtual void submitReport(std::uint32_t epoch, std::uint32_t attemptId, ReportStage stage,
                            const hid_v2::Report& report) = 0;
};

struct TransportEvent {
  enum class Kind : std::uint8_t {
    Initialized,
    InitFailed,        // code
    PairingSucceeded,  // pairingId, peer, support: new bond candidate and link
    PairingFailed,     // pairingId
    LinkUp,            // peer, support: reconnect of a host
    LinkDown,          // epoch
    LinkError,         // epoch: recovery gave up; known-host reconnect is not progressing
    ReportAccepted,    // epoch, attemptId, stage
    ReportRejected,    // epoch, attemptId, stage: definitive local failure
  };
  Kind kind = Kind::Initialized;
  std::uint32_t epoch = 0;
  std::uint32_t attemptId = 0;
  std::uint32_t pairingId = 0;  // window the pairing result belongs to
  ReportStage stage = ReportStage::Down;
  PeerId peer;
  PeerSupport support = PeerSupport::Supported;
  std::string code;  // safe local diagnostic only
};

}  // namespace padel::ports
