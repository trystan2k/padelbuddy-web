#include "sim_world.h"

#include <cstdio>

namespace padel::sim {

using ports::TransportEvent;

namespace {

const char* actionName(hid_v2::Action action) {
  switch (action) {
    case hid_v2::Action::AddPointA: return "ADD_POINT_A";
    case hid_v2::Action::RemovePointA: return "REMOVE_POINT_A";
    case hid_v2::Action::AddPointB: return "ADD_POINT_B";
    case hid_v2::Action::RemovePointB: return "REMOVE_POINT_B";
  }
  return "?";
}

std::string hex(const hid_v2::Report& report) {
  std::string out;
  char buf[4];
  for (std::size_t i = 0; i < report.size(); ++i) {
    std::snprintf(buf, sizeof buf, i == 0 ? "%02X" : " %02X", report[i]);
    out += buf;
  }
  return out;
}

hid_v2::Report downReport(hid_v2::Action action) {
  for (const auto& f : hid_v2::kFixtures) {
    if (f.action == action) return f.downReport;
  }
  return hid_v2::kNeutralReleaseReport;
}

}  // namespace

void SimWorld::post(ports::TransportEvent::Kind kind) {
  TransportEvent e;
  e.kind = kind;
  controller.onTransport(e);
}

SimWorld::SimWorld()
    : controller(clock, hid, bonds, settings, power, application::RemoteControllerConfig::fromDesignTokens()) {
  hid.setSink([this](const TransportEvent& e) { controller.onTransport(e); });
  controller.setLogSink([this](const application::LogEvent& e) { logEvent(e); });
  controller.onBattery(82);  // mock fuel gauge; the B key cycles it
}

void SimWorld::logEvent(const application::LogEvent& e) {
  if (!log_) return;
  using K = application::LogEvent::Kind;
  if (e.kind == K::Intent) {
    log_(std::string("intent ") + actionName(e.action));
  } else if (e.kind == K::ReportSubmitted) {
    const bool down = e.stage == ports::ReportStage::Down;
    log_(std::string("report ") + actionName(e.action) + (down ? " down " : " release ") +
         hex(down ? downReport(e.action) : hid_v2::kNeutralReleaseReport));
  } else {
    const char* outcome = e.outcome == core::Feedback::Sent        ? "sent (local link accepted both reports)"
                          : e.outcome == core::Feedback::NotSent   ? "not-sent"
                          : e.outcome == core::Feedback::Uncertain ? "uncertain"
                                                                   : "?";
    log_(std::string("outcome ") + outcome);
  }
}

void SimWorld::initOk() { post(TransportEvent::Kind::Initialized); }

void SimWorld::initFail(const std::string& code) {
  TransportEvent e;
  e.kind = TransportEvent::Kind::InitFailed;
  e.code = code;
  controller.onTransport(e);
}

void SimWorld::pairingSucceeds(bool unsupportedPeer) {
  TransportEvent e;
  e.kind = TransportEvent::Kind::PairingSucceeded;
  e.pairingId = hid.lastPairingId();
  e.peer = kPeer;
  e.support = unsupportedPeer ? ports::PeerSupport::Unsupported : ports::PeerSupport::Supported;
  controller.onTransport(e);
}

void SimWorld::pairingFails() {
  TransportEvent e;
  e.kind = TransportEvent::Kind::PairingFailed;
  e.pairingId = hid.lastPairingId();
  controller.onTransport(e);
}

void SimWorld::linkUp() {
  TransportEvent e;
  e.kind = TransportEvent::Kind::LinkUp;
  e.peer = kPeer;
  controller.onTransport(e);
}

void SimWorld::linkDown() {
  TransportEvent e;
  e.kind = TransportEvent::Kind::LinkDown;
  e.epoch = controller.state().epoch;
  controller.onTransport(e);
}

void SimWorld::linkError() {
  TransportEvent e;
  e.kind = TransportEvent::Kind::LinkError;
  e.epoch = controller.state().epoch;
  controller.onTransport(e);
}

void SimWorld::acceptLast() {
  const auto subs = hid.submissions();
  if (subs.empty()) return;
  TransportEvent e;
  e.kind = TransportEvent::Kind::ReportAccepted;
  e.epoch = subs.back().epoch;
  e.attemptId = subs.back().attemptId;
  e.stage = subs.back().stage;
  controller.onTransport(e);
}

void SimWorld::rejectLast() {
  const auto subs = hid.submissions();
  if (subs.empty()) return;
  TransportEvent e;
  e.kind = TransportEvent::Kind::ReportRejected;
  e.epoch = subs.back().epoch;
  e.attemptId = subs.back().attemptId;
  e.stage = subs.back().stage;
  controller.onTransport(e);
}

}  // namespace padel::sim
