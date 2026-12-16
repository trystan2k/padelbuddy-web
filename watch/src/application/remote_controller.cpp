#include "application/remote_controller.h"

#include <algorithm>

#include "design_tokens.gen.h"

namespace padel::application {

using core::Feedback;
using core::Phase;
using ports::ReportStage;
using ports::TransportEvent;

RemoteControllerConfig RemoteControllerConfig::fromDesignTokens() {
  RemoteControllerConfig config;
  config.holdToUnlockMs = tokens::kDefaultsHoldToUnlockMs;
  config.pairingWindowMs = tokens::kDefaultsPairingWindowSec * 1000;
  config.sentToastMs = tokens::kMotionToastSent;
  config.toastMs = tokens::kMotionToast;
  return config;
}

RemoteController::RemoteController(const ports::Clock& clock, ports::HidTransport& transport,
                                   ports::BondStore& bonds, ports::SettingsStore& settings,
                                   RemoteControllerConfig config)
    : clock_(clock),
      transport_(transport),
      bonds_(bonds),
      settings_(settings),
      config_(config),
      gestures_(config.holdToUnlockMs) {}

// --- serialization -----------------------------------------------------------

void RemoteController::run(std::function<void()> work) {
  queue_.push_back(std::move(work));
  if (draining_) {
    return;
  }
  draining_ = true;
  while (!queue_.empty()) {
    auto next = std::move(queue_.front());
    queue_.pop_front();
    next();
    publish();
  }
  draining_ = false;
}

void RemoteController::publish() {
  // Uncertainty can be cleared by the operator once a neutral report went through.
  state_.operatorCheckReady = state_.phase == Phase::Main && state_.uncertain && state_.linkUsable && neutralDone_;
  state_.holdActive = gestures_.unlockActive();
  state_.holdStartMs = state_.holdActive ? gestures_.startMs() : 0;
  state_.pressed = gestures_.pressedTarget();
  if (observer_) {
    observer_(state_);
  }
}

void RemoteController::emit(const LogEvent& event) const {
  if (log_) {
    log_(event);
  }
}

void RemoteController::ignore() { ++ignored_; }

// --- public entry points ------------------------------------------------------

void RemoteController::start() {
  run([this] { handleStart(); });
}
void RemoteController::onTransport(const TransportEvent& event) {
  run([this, event] { handleTransport(event); });
}
void RemoteController::onPointer(const PointerEvent& event) {
  run([this, event] { handlePointer(event); });
}
void RemoteController::onDisplay(DisplayEvent event) {
  run([this, event] { handleDisplay(event); });
}
void RemoteController::onNavigation() {
  run([this] { cancelGesture(); });
}
void RemoteController::onLocaleChanged() {
  run([this] {
    disarm();
    cancelGesture();
  });
}
void RemoteController::changeLocale(const std::string& tag) {
  run([this, tag] {
    if (!core::isSupportedLocale(tag) || tag == state_.settings.locale) {
      return;
    }
    // Same semantics as onLocaleChanged: disarm and cancel the gesture. A running attempt
    // still finishes its own release; link, epoch and bond are untouched.
    disarm();
    cancelGesture();
    state_.settings.locale = tag;
    persistSettings();
  });
}
void RemoteController::setBrightness(int percent) {
  run([this, percent] { pickOption(core::SettingOption::Brightness, percent); });
}
void RemoteController::setDimBrightness(int percent) {
  run([this, percent] { pickOption(core::SettingOption::DimBrightness, percent); });
}
void RemoteController::setDimTimeout(int seconds) {
  run([this, seconds] { pickOption(core::SettingOption::DimTimeout, seconds); });
}
void RemoteController::setSleepTimeout(int seconds) {
  run([this, seconds] { pickOption(core::SettingOption::SleepTimeout, seconds); });
}
void RemoteController::lock() {
  run([this] {
    disarm();
    cancelGesture();
  });
}
void RemoteController::tick() {
  run([this] { handleTick(); });
}

// --- operator events ---------------------------------------------------------

void RemoteController::operatorStartPairing() {
  run([this] {
    const bool open = state_.phase == Phase::NoBond || state_.phase == Phase::PairFailed ||
                      state_.phase == Phase::PairTimeout;
    if (!open || bonds_.bonded()) {
      return;  // an existing host must be forgotten first
    }
    state_.phase = Phase::Pairing;
    pairingDeadlineMs_ = clock_.nowMs() + config_.pairingWindowMs;
    pairingId_ = ++lastPairingId_;
    transport_.startPairing(pairingId_, config_.pairingWindowMs);
  });
}

void RemoteController::operatorCancelPairing() {
  run([this] {
    if (state_.phase == Phase::PairFailed || state_.phase == Phase::PairTimeout) {
      state_.phase = Phase::NoBond;  // back to the unpaired screen; the window is already closed
      return;
    }
    if (state_.phase != Phase::Pairing) {
      return;
    }
    transport_.cancelPairing();
    pairingId_ = 0;  // results of the cancelled window are stale
    state_.phase = Phase::NoBond;
  });
}

void RemoteController::operatorRetryLink() {
  run([this] {
    const auto bond = bonds_.bonded();
    if (state_.phase != Phase::LinkLost || !bond) {
      return;
    }
    state_.phase = Phase::Reconnecting;
    transport_.startReconnect(*bond);  // reconnect only; nothing is resent
  });
}

void RemoteController::operatorConfirmPwa() {
  run([this] {
    if (state_.phase == Phase::VerifyPwa) {
      state_.pwaVerified = true;
      state_.phase = Phase::Main;
      state_.armed = false;  // never arms; the hold does
    } else if (!(state_.phase == Phase::Main && state_.uncertain)) {
      return;
    }
    // The operator check clears uncertainty only once a neutral report was accepted.
    if (state_.uncertain && state_.linkUsable && neutralDone_) {
      state_.uncertain = false;
      if (state_.feedback == Feedback::Uncertain) {
        state_.feedback = Feedback::None;
      }
    }
  });
}

void RemoteController::operatorCancelPwa() {
  // Cancel leaves everything as it is: link usable, unverified, disarmed.
}

void RemoteController::operatorForgetHost(bool confirmed) {
  run([this, confirmed] {
    const auto peer = bonds_.bonded();
    if (!confirmed || !peer) {
      return;
    }
    transport_.disconnect();
    transport_.forgetPeer(*peer);
    bonds_.forget();
    if (attempt_) {
      state_.uncertain = true;  // an outcome we never saw stays unresolved
      state_.feedback = Feedback::Uncertain;
    }
    clearAttempt();
    neutral_.reset();
    linkActive_ = false;
    neutralDone_ = false;
    state_.busy = false;
    state_.bonded = false;
    state_.linkUsable = false;
    state_.pwaVerified = false;
    state_.armed = false;
    state_.epoch += 1;
    state_.phase = Phase::NoBond;
    cancelGesture();
  });
}

// --- settings ----------------------------------------------------------------

void RemoteController::pickOption(core::SettingOption option, int value) {
  const auto values = core::optionValues(option);
  if (std::find(values.begin(), values.end(), value) == values.end() ||
      !core::optionEnabled(option, value, state_.settings) ||
      value == core::optionCurrent(option, state_.settings)) {
    return;
  }
  switch (option) {
    case core::SettingOption::Brightness: state_.settings.brightnessPercent = value; break;
    case core::SettingOption::DimBrightness: state_.settings.dimBrightnessPercent = value; break;
    case core::SettingOption::DimTimeout: state_.settings.dimAfterSec = value; break;
    case core::SettingOption::SleepTimeout: state_.settings.sleepAfterSec = value; break;
  }
  persistSettings();
}

void RemoteController::persistSettings() {
  if (!settings_.save(core::toStored(state_.settings))) {
    setFeedback(Feedback::SaveFailed, config_.toastMs);  // the value stays for this session only
  }
}

// --- boot --------------------------------------------------------------------

void RemoteController::handleStart() {
  state_ = core::RemoteState{};
  // Preferences load before the transport starts; load never writes back and never
  // touches the bond.
  const auto stored = settings_.load();
  state_.settings = core::sanitize(stored ? &*stored : nullptr).settings;
  state_.bonded = bonds_.bonded().has_value();
  transport_.initialize();
}

// --- transport events --------------------------------------------------------

void RemoteController::handleTransport(const TransportEvent& event) {
  using Kind = TransportEvent::Kind;
  if (state_.phase == Phase::InitFailed) {
    return ignore();  // fatal: no transport use, no recovery in this slice
  }
  if (state_.phase == Phase::Booting) {
    if (event.kind == Kind::InitFailed) {
      state_.phase = Phase::InitFailed;
      state_.diagnosticCode = event.code;
    } else if (event.kind == Kind::Initialized) {
      if (const auto bond = bonds_.bonded()) {
        state_.phase = Phase::Reconnecting;
        transport_.startReconnect(*bond);
      } else {
        state_.phase = Phase::NoBond;
      }
    } else {
      ignore();
    }
    return;
  }

  switch (event.kind) {
    case Kind::Initialized:
    case Kind::InitFailed:
      return ignore();
    case Kind::PairingSucceeded: {
      if (state_.phase == Phase::Pairing && expirePairingIfDue()) {
        transport_.rejectPeer(event.peer);  // the window closed before this result arrived
        return;
      }
      if (state_.phase != Phase::Pairing || event.pairingId != pairingId_) {
        transport_.rejectPeer(event.peer);  // stale, late or unsolicited
        return ignore();
      }
      if (event.support == ports::PeerSupport::Unsupported || !bonds_.save(event.peer)) {
        transport_.rejectPeer(event.peer);
        state_.phase = Phase::PairFailed;
        return;
      }
      state_.bonded = true;
      state_.phase = Phase::Paired;
      linkAccepted(event.peer);
      return;
    }
    case Kind::PairingFailed:
      if (state_.phase == Phase::Pairing && expirePairingIfDue()) {
        return;  // it timed out; it did not fail
      }
      if (state_.phase != Phase::Pairing || event.pairingId != pairingId_) {
        return ignore();
      }
      state_.phase = Phase::PairFailed;
      return;
    case Kind::LinkUp: {
      const auto bond = bonds_.bonded();
      if (!bond || *bond != event.peer || event.support == ports::PeerSupport::Unsupported) {
        transport_.rejectPeer(event.peer);  // unknown, forgotten or unsupported host
        return ignore();
      }
      const bool wantsLink = state_.phase == Phase::Reconnecting ||
                             state_.phase == Phase::LinkLost || state_.phase == Phase::Main;
      if (linkActive_ || !wantsLink) {
        return ignore();
      }
      linkAccepted(event.peer);
      return;
    }
    case Kind::LinkDown:
      if (!linkActive_ || event.epoch != state_.epoch) {
        return ignore();
      }
      linkLost(false);
      return;
    case Kind::LinkError:
      if (event.epoch != state_.epoch) {
        return ignore();  // an error of an earlier link must not end the current session
      }
      if (linkActive_) {
        linkLost(true);
      } else if (state_.phase == Phase::Reconnecting || state_.phase == Phase::Main) {
        state_.phase = Phase::LinkLost;
      } else {
        ignore();
      }
      return;
    case Kind::ReportAccepted:
    case Kind::ReportRejected: {
      if (event.epoch != state_.epoch) {
        return ignore();
      }
      const bool accepted = event.kind == Kind::ReportAccepted;
      if (neutral_ && neutral_->id == event.attemptId && event.stage == ReportStage::Neutral) {
        const Neutral done = *neutral_;
        neutral_.reset();
        return accepted ? onNeutralAccepted(done) : onNeutralFailed(done);
      }
      if (!attempt_ || attempt_->id != event.attemptId) {
        return ignore();
      }
      if (attempt_->stage == AttemptStage::DownPending && event.stage == ReportStage::Down) {
        if (accepted) {
          attempt_->stage = AttemptStage::Interval;
          attempt_->upAtMs = clock_.nowMs() + config_.reportIntervalMs;
        } else {
          attemptFailedDefinitively();
        }
        return;
      }
      if (attempt_->stage == AttemptStage::UpPending && event.stage == ReportStage::Up) {
        if (accepted) {
          clearAttempt();
          state_.busy = false;
          setFeedback(Feedback::Sent, config_.sentToastMs);
          emit({LogEvent::Kind::Outcome, {}, ReportStage::Up, Feedback::Sent});
        } else {
          enterUncertain();
        }
        return;
      }
      return ignore();
    }
  }
}

void RemoteController::linkAccepted(const ports::PeerId& /*peer*/) {
  state_.epoch += 1;
  linkActive_ = true;
  neutralDone_ = false;
  state_.pwaVerified = false;
  submitNeutral(NeutralPurpose::Ready);
}

void RemoteController::submitNeutral(NeutralPurpose purpose) {
  const std::uint32_t id = nextId();
  neutral_ = Neutral{id, purpose, clock_.nowMs() + config_.submitWatchdogMs};
  transport_.submitReport(state_.epoch, id, ReportStage::Neutral, hid_v2::kNeutralReleaseReport);
}

void RemoteController::onNeutralAccepted(const Neutral& neutral) {
  neutralDone_ = true;
  if (neutral.purpose == NeutralPurpose::Ready) {
    state_.linkUsable = true;
    state_.pwaVerified = false;  // a fresh, explicit operator check is required every epoch
    state_.phase = Phase::VerifyPwa;
  }
}

void RemoteController::onNeutralFailed(const Neutral& neutral) {
  if (neutral.purpose == NeutralPurpose::Ready) {
    transport_.disconnect();
    linkLost(true);
  }
  // Recovery neutral failure: uncertainty simply stays until a reconnect neutralizes.
}

// --- local attempt -----------------------------------------------------------

void RemoteController::requestAction(hid_v2::Action action) {
  if (!eligibility().action || attempt_) {
    return;
  }
  const auto fixture = std::find_if(hid_v2::kFixtures.begin(), hid_v2::kFixtures.end(),
                                    [action](const hid_v2::Fixture& f) { return f.action == action; });
  const std::uint32_t id = nextId();
  attempt_ = Attempt{id, action, AttemptStage::DownPending, clock_.nowMs() + config_.submitWatchdogMs, 0};
  state_.busy = true;
  state_.inFlight = action;
  state_.feedback = Feedback::None;
  feedbackUntilMs_ = 0;
  emit({LogEvent::Kind::Intent, action, ReportStage::Down, Feedback::None});
  emit({LogEvent::Kind::ReportSubmitted, action, ReportStage::Down, Feedback::None});
  transport_.submitReport(state_.epoch, id, ReportStage::Down, fixture->downReport);
}

void RemoteController::submitUp() {
  attempt_->stage = AttemptStage::UpPending;
  attempt_->deadlineMs = clock_.nowMs() + config_.submitWatchdogMs;
  emit({LogEvent::Kind::ReportSubmitted, attempt_->action, ReportStage::Up, Feedback::None});
  transport_.submitReport(state_.epoch, attempt_->id, ReportStage::Up, hid_v2::kNeutralReleaseReport);
}

void RemoteController::attemptFailedDefinitively() {
  clearAttempt();
  state_.busy = false;
  disarm();
  setFeedback(Feedback::NotSent, config_.toastMs);
  emit({LogEvent::Kind::Outcome, {}, ReportStage::Down, Feedback::NotSent});
}

void RemoteController::enterUncertain() {
  clearAttempt();
  state_.busy = false;
  state_.uncertain = true;
  neutralDone_ = false;
  disarm();
  state_.feedback = Feedback::Uncertain;  // persists until recovery and operator check
  feedbackUntilMs_ = 0;
  emit({LogEvent::Kind::Outcome, {}, ReportStage::Up, Feedback::Uncertain});
  if (linkActive_ && state_.linkUsable && !neutral_) {
    submitNeutral(NeutralPurpose::Recovery);  // best-effort release; never a resend
  }
}

void RemoteController::linkLost(bool terminal) {
  const bool wasMain = state_.phase == Phase::Main;
  if (attempt_) {
    clearAttempt();
    state_.busy = false;
    state_.uncertain = true;
    state_.feedback = Feedback::Uncertain;
    feedbackUntilMs_ = 0;
    emit({LogEvent::Kind::Outcome, {}, ReportStage::Up, Feedback::Uncertain});
  }
  neutral_.reset();
  disarm();
  cancelGesture();
  linkActive_ = false;
  neutralDone_ = false;
  state_.linkUsable = false;
  state_.pwaVerified = false;
  state_.epoch += 1;  // every outstanding callback of the old epoch is stale now
  if (terminal) {
    state_.phase = Phase::LinkLost;
    return;
  }
  state_.phase = wasMain ? Phase::Main : Phase::Reconnecting;
  if (const auto bond = bonds_.bonded()) {
    transport_.startReconnect(*bond);  // known host only; no old report is sent again
  }
}

// --- display, gestures, timers ----------------------------------------------

void RemoteController::handleDisplay(DisplayEvent event) {
  switch (event) {
    case DisplayEvent::Dim:
      if (state_.display == core::DisplayState::Bright) {
        state_.display = core::DisplayState::Dimmed;  // arm state is preserved
        cancelGesture();
      }
      break;
    case DisplayEvent::Sleep:
      state_.display = core::DisplayState::Asleep;
      disarm();
      cancelGesture();
      break;
    case DisplayEvent::Wake:
      if (state_.display != core::DisplayState::Bright) {
        state_.display = core::DisplayState::Bright;
        cancelGesture();
      }
      break;
  }
}

core::Eligibility RemoteController::eligibility() const {
  const bool ready = state_.phase == Phase::Main && state_.linkUsable && state_.pwaVerified &&
                     !state_.uncertain && !state_.busy &&
                     state_.display == core::DisplayState::Bright;
  return {ready && !state_.armed, ready && state_.armed};
}

void RemoteController::handlePointer(const PointerEvent& event) {
  using Kind = PointerEvent::Kind;
  const std::uint64_t now = clock_.nowMs();
  switch (event.kind) {
    case Kind::Down:
      if (state_.display != core::DisplayState::Bright) {
        state_.display = core::DisplayState::Bright;  // first touch only wakes
        gestures_.swallow(event.pointerId);
        return;
      }
      if (state_.armed && state_.busy && core::actionFor(event.target)) {
        gestures_.swallow(event.pointerId);
        setFeedback(Feedback::Busy, config_.toastMs);  // one attempt at a time; nothing queued
        return;
      }
      gestures_.onDown(event.pointerId, event.target, now, eligibility());
      return;
    case Kind::Move:
      gestures_.onMove(event.pointerId, event.target);
      return;
    case Kind::Cancel:
      gestures_.onCancel(event.pointerId);
      return;
    case Kind::Up: {
      const core::GestureResult result = gestures_.onUp(event.pointerId, event.target, now);
      if (result.kind == core::GestureResult::Kind::Unlock && eligibility().unlock) {
        state_.armed = true;
        state_.feedback = Feedback::None;
        feedbackUntilMs_ = 0;
      } else if (result.kind == core::GestureResult::Kind::Fire) {
        requestAction(result.action);
      }
      return;
    }
  }
}

// Close the pairing window if its deadline has passed on the clock, whatever event or tick
// notices it first. Returns true when it just expired.
bool RemoteController::expirePairingIfDue() {
  if (state_.phase != Phase::Pairing || clock_.nowMs() < pairingDeadlineMs_) {
    return false;
  }
  transport_.cancelPairing();
  state_.phase = Phase::PairTimeout;
  pairingId_ = 0;  // nothing from this window is accepted any more
  return true;
}

void RemoteController::handleTick() {
  const std::uint64_t now = clock_.nowMs();
  expirePairingIfDue();
  if (neutral_ && now >= neutral_->deadlineMs) {
    const Neutral expired = *neutral_;
    neutral_.reset();
    onNeutralFailed(expired);
  }
  if (attempt_) {
    if (attempt_->stage == AttemptStage::Interval) {
      if (now >= attempt_->upAtMs) {
        submitUp();
      }
    } else if (now >= attempt_->deadlineMs) {
      enterUncertain();  // result unknown: the report may have reached the link
    }
  }
  if (feedbackUntilMs_ != 0 && now >= feedbackUntilMs_) {
    state_.feedback = Feedback::None;
    feedbackUntilMs_ = 0;
  }
}

std::optional<std::uint64_t> RemoteController::nextDeadlineMs() const {
  std::optional<std::uint64_t> next;
  const auto consider = [&next](std::uint64_t at) {
    if (!next || at < *next) {
      next = at;
    }
  };
  if (state_.phase == Phase::Pairing) {
    consider(pairingDeadlineMs_);
  }
  if (neutral_) {
    consider(neutral_->deadlineMs);
  }
  if (attempt_) {
    consider(attempt_->stage == AttemptStage::Interval ? attempt_->upAtMs : attempt_->deadlineMs);
  }
  if (feedbackUntilMs_ != 0) {
    consider(feedbackUntilMs_);
  }
  return next;
}

void RemoteController::clearAttempt() {
  attempt_.reset();
  state_.inFlight.reset();
}

void RemoteController::disarm() { state_.armed = false; }

void RemoteController::cancelGesture() { gestures_.cancelActive(); }

void RemoteController::setFeedback(Feedback feedback, std::uint32_t durationMs) {
  state_.feedback = feedback;
  feedbackUntilMs_ = clock_.nowMs() + durationMs;
}

}  // namespace padel::application
