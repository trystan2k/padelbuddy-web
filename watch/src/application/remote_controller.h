#pragma once

// Score-free HID controller. One event-driven owner of link, verification, arm and
// the single in-flight local attempt. React stays the only scoring authority: this
// code never models a score, an ACK or a replay.

#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <utility>
#include <string>
#include <vector>

#include "core/remote_state.h"
#include "ports/bond_store.h"
#include "ports/clock.h"
#include "ports/display_power.h"
#include "ports/hid_transport.h"
#include "ports/settings_store.h"

namespace padel::application {

struct RemoteControllerConfig {
  std::uint32_t holdToUnlockMs;
  std::uint32_t pairingWindowMs;
  std::uint32_t sentToastMs;
  std::uint32_t toastMs;
  // Simulator-only local transport values; firmware measures its own on hardware.
  std::uint32_t reportIntervalMs = 40;   // between the down report and the neutral release
  std::uint32_t submitWatchdogMs = 2000;  // local submission deadline, not a sync protocol timer

  static RemoteControllerConfig fromDesignTokens();
};

struct PointerEvent {
  enum class Kind : std::uint8_t { Down, Move, Up, Cancel };
  Kind kind;
  int pointerId;
  core::Target target;
};

enum class DisplayEvent : std::uint8_t { Dim, Sleep, Wake };

// Local-only trace for the simulator log: intent, report stage and local outcome.
struct LogEvent {
  enum class Kind : std::uint8_t { Intent, ReportSubmitted, Outcome };
  Kind kind;
  hid_v2::Action action = hid_v2::Action::AddPointA;
  ports::ReportStage stage = ports::ReportStage::Down;
  core::Feedback outcome = core::Feedback::None;
};

class RemoteController {
 public:
  RemoteController(const ports::Clock& clock, ports::HidTransport& transport,
                   ports::BondStore& bonds, ports::SettingsStore& settings, ports::DisplayPower& power,
                   RemoteControllerConfig config);

  // All entry points are serialized: calls made while an event is being handled
  // (for example a synchronous fake transport) are queued and run in order.
  void start();
  void onTransport(const ports::TransportEvent& event);
  void onPointer(const PointerEvent& event);
  void onDisplay(DisplayEvent event);
  void onNavigation();
  void onLocaleChanged();
  // Explicit picks. A disabled, unsupported or unchanged value is a no-op with no write.
  // The new value applies at once; a failed save keeps it for this session and toasts.
  void changeLocale(const std::string& tag);
  void setBrightness(int percent);
  void setDimBrightness(int percent);
  void setDimTimeout(int seconds);
  void setSleepTimeout(int seconds);
  void lock();  // disarm, cancel the gesture and leave Settings
  // Latched local hardware fault (e.g. panel power): hwfail screen, disarmed, no re-arm until
  // the next start(). The first code wins; transport events are ignored from then on.
  void hardwareFault(const std::string& code);
  // Settings route (RAM only). Opening disarms and cancels the gesture; link events keep
  // being processed while it is open.
  void openSettings();
  void openPage(core::Route page);  // from the Settings list to one of its pages
  void back();                      // page -> Settings -> the phase screen
  // Battery reading in percent; nullopt when the fuel gauge gives none. Never wakes or
  // resets inactivity.
  void onBattery(std::optional<int> percent);
  // True while a wake touch (and any second finger during it) is still down: the UI must
  // not treat those pointers as taps.
  bool wakeTouchActive() const { return !wakePointers_.empty(); }
  void operatorStartPairing();
  void operatorCancelPairing();  // also leaves PairFailed / PairTimeout
  void operatorRetryLink();      // LinkLost with a bond: try the known host again
  void operatorConfirmPwa();  // also the operator check that clears uncertainty
  void operatorCancelPwa();
  void operatorForgetHost(bool confirmed);
  void tick();

  const core::RemoteState& state() const { return state_; }
  std::optional<std::uint64_t> nextDeadlineMs() const;
  // Stale, duplicate or unexpected transport events dropped so far.
  std::uint32_t ignoredTransportEvents() const { return ignored_; }
  void setObserver(std::function<void(const core::RemoteState&)> observer) { observer_ = std::move(observer); }
  void setLogSink(std::function<void(const LogEvent&)> sink) { log_ = std::move(sink); }

 private:
  enum class AttemptStage : std::uint8_t { DownPending, Interval, UpPending };
  struct Attempt {
    std::uint32_t id;
    hid_v2::Action action;
    AttemptStage stage;
    std::uint64_t deadlineMs;  // local submission watchdog
    std::uint64_t upAtMs;      // when the release is due, in Interval
  };
  enum class NeutralPurpose : std::uint8_t { Ready, Recovery };
  struct Neutral {
    std::uint32_t id;
    NeutralPurpose purpose;
    std::uint64_t deadlineMs;
  };

  void run(std::function<void()> work);
  void drain();

  void pickOption(core::SettingOption option, int value);
  void persistSettings();

  void handleStart();
  void handleTransport(const ports::TransportEvent& event);
  void handlePointer(const PointerEvent& event);
  void handleDisplay(DisplayEvent event);
  void handleTick();

  void enterDim();
  void enterSleep();
  void wakeDisplay(std::uint64_t nowMs);
  void runDisplayDeadlines(std::uint64_t nowMs);
  void applyPower();
  void openSettingsNow();

  void linkAccepted(const ports::PeerId& peer);
  void submitNeutral(NeutralPurpose purpose);
  void onNeutralAccepted(const Neutral& neutral);
  void onNeutralFailed(const Neutral& neutral);
  void requestAction(hid_v2::Action action);
  void submitUp();
  void attemptFailedDefinitively();
  void enterUncertain();
  void linkLost(bool terminal);
  void disarm();
  bool expirePairingIfDue();
  void clearAttempt();
  void cancelGesture();
  void setFeedback(core::Feedback feedback, std::uint32_t durationMs);
  core::Eligibility eligibility() const;
  void ignore();
  void publish();
  void emit(const LogEvent& event) const;
  std::uint32_t nextId() { return ++lastId_; }

  const ports::Clock& clock_;
  ports::HidTransport& transport_;
  ports::BondStore& bonds_;
  ports::SettingsStore& settings_;
  ports::DisplayPower& power_;
  RemoteControllerConfig config_;
  core::RemoteState state_;
  core::GestureTracker gestures_;

  bool linkActive_ = false;  // link up (neutral pending or usable)
  bool neutralDone_ = false; // a neutral report was accepted since the last uncertainty
  std::uint64_t pairingDeadlineMs_ = 0;
  std::uint64_t feedbackUntilMs_ = 0;
  std::uint64_t lastInteractionMs_ = 0;  // last pointer Down/Move/Up or manual Dim
  std::optional<std::pair<core::DisplayState, int>> powerApplied_;
  std::vector<int> wakePointers_;  // pointers of the wake touch, consumed to their release
  std::optional<Attempt> attempt_;
  std::optional<Neutral> neutral_;
  std::uint32_t lastId_ = 0;
  std::uint32_t lastPairingId_ = 0;
  std::uint32_t pairingId_ = 0;  // the open pairing window, if any
  std::uint32_t ignored_ = 0;

  std::deque<std::function<void()>> queue_;
  bool draining_ = false;
  std::function<void(const core::RemoteState&)> observer_;
  std::function<void(const LogEvent&)> log_;
};

}  // namespace padel::application
