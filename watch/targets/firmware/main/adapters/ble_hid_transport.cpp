#include "adapters/ble_hid_transport.h"

#include <cstdio>
#include <utility>

#include "adapters/fault_codes.h"

namespace padel::firmware {

using ports::ReportStage;
using ports::TransportEvent;
using Kind = TransportEvent::Kind;

std::string formatReportTrace(ReportStage stage, const hid_v2::Report& report) {
  const char* name = stage == ReportStage::Down ? "down" : stage == ReportStage::Up ? "up" : "neutral";
  std::string line = std::string("report ") + name;
  for (const std::uint8_t byte : report) {
    char hex[4];
    std::snprintf(hex, sizeof(hex), " %02x", static_cast<unsigned>(byte));
    line += hex;
  }
  return line;
}

BleHidTransport::BleHidTransport(BleHidDriver& driver, const ports::Clock& clock, Sink sink, Trace trace)
    : driver_(driver), clock_(clock), sink_(std::move(sink)), trace_(std::move(trace)) {}

void BleHidTransport::emit(const TransportEvent& event) const {
  if (sink_) {
    sink_(event);
  }
}

void BleHidTransport::emitReportResult(const Pending& pending, bool ok) const {
  TransportEvent e;
  e.kind = ok ? Kind::ReportAccepted : Kind::ReportRejected;
  e.epoch = pending.epoch;
  e.attemptId = pending.attemptId;
  e.stage = pending.stage;
  emit(e);
}

void BleHidTransport::emitPairingFailed(std::uint32_t pairingId) const {
  TransportEvent e;
  e.kind = Kind::PairingFailed;
  e.pairingId = pairingId;
  emit(e);
}

bool BleHidTransport::windowOpen() const { return mode_ == Mode::Pairing && clock_.nowMs() < windowEndMs_; }

// --- commands ----------------------------------------------------------------

void BleHidTransport::initialize() {
  if (initFailure_ != nullptr) {
    TransportEvent e;
    e.kind = Kind::InitFailed;
    e.code = initFailure_;
    emit(e);
    return;
  }
  driver_.initialize();
}

void BleHidTransport::startPairing(std::uint32_t pairingId, std::uint32_t windowMs) {
  if (!ready_ || link_ != Link::None || connected_ || closing_) {
    emitPairingFailed(pairingId);  // no usable radio, or a host is still attached
    return;
  }
  mode_ = Mode::Pairing;
  pairingId_ = pairingId;
  windowEndMs_ = clock_.nowMs() + windowMs;
  retryAtMs_.reset();
  epochBumpedByDisconnect_ = false;
  beginAdvertising();
}

void BleHidTransport::cancelPairing() {
  if (mode_ == Mode::Pairing) {
    endPairingWindow();
  }
}

void BleHidTransport::startReconnect(const ports::PeerId& peer) {
  if (mode_ == Mode::Pairing) {
    endPairingWindow(false);  // the bond named here is the one to reconnect to
  }
  mode_ = Mode::Reconnecting;
  reconnectPeer_ = peer;
  failures_ = 0;
  retryAtMs_.reset();
  epochBumpedByDisconnect_ = false;
  if (link_ == Link::None) {
    beginAdvertising();
  }
}

void BleHidTransport::rejectPeer(const ports::PeerId& peer) {
  if (link_ != Link::Candidate || peer != linkPeer_) {
    return;  // not a link this adapter handed to the controller
  }
  const bool newBond = linkNewBond_;
  link_ = Link::None;
  dropConnection();
  if (newBond) {
    removeNewBond(peer);  // a host the controller refused must not keep a bond
  }
  if (mode_ == Mode::Reconnecting) {
    countFailure();
  }
}

void BleHidTransport::disconnect() {
  if (link_ == Link::Accepted) {
    ++epoch_;  // the controller counts this link end as a new epoch
    epochBumpedByDisconnect_ = true;
  }
  link_ = Link::None;
  pending_.reset();
  dropConnection();
}

void BleHidTransport::forgetPeer(const ports::PeerId& peer) {
  if (mode_ == Mode::Pairing) {
    endPairingWindow();
  }
  mode_ = Mode::Idle;
  reconnectPeer_.reset();
  retryAtMs_.reset();
  if (advertising_) {
    advertising_ = false;
    driver_.stopAdvertising();
  }
  if (!epochBumpedByDisconnect_) {
    ++epoch_;  // the controller always counts a forget as a new epoch
  }
  epochBumpedByDisconnect_ = false;
  driver_.deleteBond(peer);  // the bond only: settings and everything else stay
}

void BleHidTransport::submitReport(std::uint32_t epoch, std::uint32_t attemptId, ReportStage stage,
                                   const hid_v2::Report& report) {
  if (link_ == Link::Candidate) {
    link_ = Link::Accepted;  // the controller took the link: its first report is the neutral one
    if (mode_ == Mode::Reconnecting) {
      mode_ = Mode::Idle;
      failures_ = 0;
      retryAtMs_.reset();
    }
  }
  if (link_ != Link::Accepted || pending_) {
    // No usable link, or a report is already in flight: refuse, never queue.
    emitReportResult({0, epoch, attemptId, stage, 0}, false);
    return;
  }
  epoch_ = epoch;
  epochBumpedByDisconnect_ = false;
  pending_ = Pending{++lastToken_, epoch, attemptId, stage, clock_.nowMs() + kReportTimeoutMs};
  if (trace_) {
    trace_(formatReportTrace(stage, report));
  }
  driver_.sendReport(pending_->token, report);
}

// --- driver events -----------------------------------------------------------

void BleHidTransport::onDriverEvent(const DriverEvent& event) {
  switch (event.kind) {
    case DriverEvent::Kind::Ready: {
      ready_ = true;
      TransportEvent e;
      e.kind = Kind::Initialized;
      emit(e);
      return;
    }
    case DriverEvent::Kind::InitFailed: {
      TransportEvent e;
      e.kind = Kind::InitFailed;
      e.code = event.code;
      emit(e);
      return;
    }
    case DriverEvent::Kind::Connected: return onConnected(event);
    case DriverEvent::Kind::Secured: return onSecured(event);
    case DriverEvent::Kind::SecurityFailed: return onSecurityFailed();
    case DriverEvent::Kind::Disconnected: return onDisconnected();
    case DriverEvent::Kind::AdvertisingEnded: return onAdvertisingEnded();
    case DriverEvent::Kind::ReportResult: {
      if (!pending_ || pending_->token != event.token) {
        return;  // late result of a report the link loss already dropped
      }
      const Pending done = *pending_;
      pending_.reset();
      emitReportResult(done, event.ok);
      return;
    }
  }
}

void BleHidTransport::onConnected(const DriverEvent& event) {
  connected_ = true;
  closing_ = false;
  advertising_ = false;  // a connection ends connectable advertising
  const bool unknownHost = mode_ == Mode::Reconnecting && !event.peer.empty() && reconnectPeer_ &&
                           event.peer != *reconnectPeer_;
  if (mode_ == Mode::Idle || unknownHost || link_ != Link::None) {
    dropConnection();  // nobody asked for a host now, or it is not the bonded one
    return;
  }
  if (mode_ == Mode::Reconnecting) {
    securityDeadlineMs_ = clock_.nowMs() + kSecurityDeadlineMs;
  }
}

void BleHidTransport::onSecured(const DriverEvent& event) {
  if (closing_) {
    if (event.newBond && link_ == Link::None && mode_ != Mode::Reconnecting) {
      removeNewBond(event.peer);  // a host we are already dropping must not keep a new bond
    } else if (event.newBond && link_ == Link::None) {
      driver_.deleteBond(event.peer);  // reconnecting: another bond is the real one, remove by id only
    }
    return;
  }
  connected_ = true;
  advertising_ = false;
  securityDeadlineMs_.reset();  // it secured in time
  if (link_ != Link::None) {
    return;
  }
  if (mode_ == Mode::Pairing) {
    if (!windowOpen()) {
      dropConnection();
      if (event.newBond) {
        removeNewBond(event.peer);  // too late: the window is closed
      }
      return;
    }
    const std::uint32_t id = pairingId_;
    mode_ = Mode::Idle;  // the window is over; the controller decides what the result means
    pairingId_ = 0;
    link_ = Link::Candidate;
    linkPeer_ = event.peer;
    linkNewBond_ = event.newBond;
    TransportEvent e;
    e.kind = Kind::PairingSucceeded;
    e.pairingId = id;
    e.peer = event.peer;
    e.support = event.supported ? ports::PeerSupport::Supported : ports::PeerSupport::Unsupported;
    emit(e);
    return;
  }
  if (mode_ == Mode::Reconnecting) {
    const bool knownHost = reconnectPeer_ && event.peer == *reconnectPeer_;
    if (!knownHost || event.newBond || !event.supported) {
      // Another host, or the bonded one asking for a new bond outside the pairing window.
      dropConnection();
      if (!knownHost && event.newBond) {
        driver_.deleteBond(event.peer);
      }
      if (knownHost) {
        countFailure();
      }
      return;
    }
    link_ = Link::Candidate;
    linkPeer_ = event.peer;
    linkNewBond_ = false;
    TransportEvent e;
    e.kind = Kind::LinkUp;
    e.peer = event.peer;
    e.support = ports::PeerSupport::Supported;
    emit(e);
    return;
  }
  dropConnection();  // nobody asked for a host now, so nobody may bond
  if (event.newBond) {
    removeNewBond(event.peer);
  }
}

void BleHidTransport::onSecurityFailed() {
  // The driver closes the link itself; Disconnected follows.
  if (mode_ == Mode::Pairing && link_ == Link::None) {
    const std::uint32_t id = pairingId_;
    endPairingWindow();
    emitPairingFailed(id);
  } else if (mode_ == Mode::Reconnecting && link_ == Link::None) {
    countFailure();
  }
}

void BleHidTransport::onDisconnected() {
  connected_ = false;
  advertising_ = false;
  securityDeadlineMs_.reset();
  if (closing_) {
    closing_ = false;
    resumeAdvertising();
    return;
  }
  if (link_ == Link::Accepted) {
    const std::uint32_t lostEpoch = epoch_;
    link_ = Link::None;
    pending_.reset();  // the in-flight report is not retried; the controller marks it uncertain
    ++epoch_;
    TransportEvent e;
    e.kind = Kind::LinkDown;
    e.epoch = lostEpoch;
    emit(e);
    return;
  }
  const bool wasCandidate = link_ == Link::Candidate;
  link_ = Link::None;
  if (mode_ == Mode::Reconnecting) {
    if (wasCandidate || retryAtMs_ == std::nullopt) {
      countFailure();
    }
  } else {
    if (mode_ == Mode::Pairing) {
      purgeOrphanBond();  // it authenticated, then dropped before the controller accepted it
    }
    resumeAdvertising();
  }
}

void BleHidTransport::onAdvertisingEnded() {
  advertising_ = false;
  if (mode_ == Mode::Pairing) {
    const std::uint32_t id = pairingId_;
    endPairingWindow();
    emitPairingFailed(id);
  } else if (mode_ == Mode::Reconnecting && link_ == Link::None && !connected_) {
    countFailure();
  }
}

// --- timers ------------------------------------------------------------------

void BleHidTransport::tick() {
  const std::uint64_t now = clock_.nowMs();
  if (securityDeadlineMs_ && now >= *securityDeadlineMs_) {
    securityDeadlineMs_.reset();
    if (mode_ == Mode::Reconnecting && link_ == Link::None && connected_) {
      dropConnection();
      countFailure();
    }
  }
  if (pending_ && now >= pending_->deadlineMs) {
    const Pending stuck = *pending_;
    pending_.reset();  // freed, not retried; a late driver result is stale
    emitReportResult(stuck, false);
  }
  if (mode_ == Mode::Pairing && now >= windowEndMs_) {
    const std::uint32_t id = pairingId_;
    endPairingWindow();
    emitPairingFailed(id);  // the controller turns this into a timeout
    return;
  }
  if (mode_ == Mode::Reconnecting && retryAtMs_ && now >= *retryAtMs_) {
    retryAtMs_.reset();
    beginAdvertising();
  }
}

// --- helpers -----------------------------------------------------------------

void BleHidTransport::endPairingWindow(bool purge) {
  mode_ = Mode::Idle;
  pairingId_ = 0;
  if (advertising_) {
    advertising_ = false;
    driver_.stopAdvertising();
  }
  if (connected_ && link_ == Link::None) {
    dropConnection();  // an unfinished pairing attempt
  }
  if (purge && link_ == Link::None) {
    purgeOrphanBond();
  }
}

void BleHidTransport::purgeOrphanBond() {
  // A window only opens with no bond, so any bond present with no link handed to the controller
  // was stored by the stack at authentication for a host that never became usable.
  if (const auto orphan = driver_.bondedPeer()) {
    driver_.deleteBond(*orphan);
  }
}

void BleHidTransport::removeNewBond(const ports::PeerId& peer) {
  driver_.deleteBond(peer);
  purgeOrphanBond();
}

void BleHidTransport::dropConnection() {
  securityDeadlineMs_.reset();
  if (!connected_) {
    return;
  }
  connected_ = false;
  closing_ = true;
  driver_.disconnect();
}

void BleHidTransport::beginAdvertising() {
  if (advertising_ || connected_ || closing_ || mode_ == Mode::Idle) {
    return;
  }
  advertising_ = true;
  driver_.startAdvertising(mode_ == Mode::Pairing ? AdvertisingMode::Open : AdvertisingMode::Bonded);
}

void BleHidTransport::resumeAdvertising() {
  if (link_ != Link::None) {
    return;
  }
  if (windowOpen() || (mode_ == Mode::Reconnecting && !retryAtMs_)) {
    beginAdvertising();
  }
}

void BleHidTransport::countFailure() {
  if (advertising_) {
    advertising_ = false;
    driver_.stopAdvertising();
  }
  ++failures_;
  if (failures_ > kBackoffMs.size()) {
    mode_ = Mode::Idle;  // bounded: stop trying until the operator asks again
    retryAtMs_.reset();
    TransportEvent e;
    e.kind = Kind::LinkError;
    e.epoch = epoch_;
    e.code = fault::kHidReconnect;
    emit(e);
    return;
  }
  retryAtMs_ = clock_.nowMs() + kBackoffMs[failures_ - 1];
}

}  // namespace padel::firmware
