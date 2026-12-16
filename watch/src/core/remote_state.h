#pragma once

// Score-free HID remote state and pointer-gesture reducer. No ports, no I/O, no
// score: this is the model the presenter reads and the controller mutates.

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "core/settings.h"
#include "hid_v2_fixtures.h"

namespace padel::core {

enum class Phase : std::uint8_t {
  Booting,
  InitFailed,     // fatal init: safe diagnostic code, no transport
  NoBond,         // nothing paired; explicit pairing needed
  Pairing,        // timed pairing window open
  PairFailed,
  PairTimeout,
  Paired,         // authorized host bonded; neutral report pending before ready
  Reconnecting,   // known bond, link not up yet (boot or before first usable link)
  LinkLost,       // recovery gave up or the neutral report failed
  VerifyPwa,      // link usable; operator must confirm the foreground PWA
  Main,           // remote controls; `armed` and `linkUsable` say what may happen
};

enum class Feedback : std::uint8_t { None, Sent, NotSent, Uncertain, Busy, SaveFailed, BatteryLow };

// RAM-only Settings navigation. Never stored; sleep and Lock clear it.
enum class Route : std::uint8_t {
  None,
  Settings,
  Language,
  Brightness,
  DimBrightness,
  DimTimeout,
  SleepTimeout,
  About,
  Mode,  // Control mode page: HID-only build, read-only
};

enum class DisplayState : std::uint8_t { Bright, Dimmed, Asleep };

// Hit-test result the UI reports for every pointer event.
enum class Target : std::uint8_t {
  None,
  UnlockBar,
  ButtonAPlus,
  ButtonAMinus,
  ButtonBPlus,
  ButtonBMinus,
  Card,   // non-interactive area of a team card
  DimButton,       // footer Dim, a tap target like the buttons
  SettingsButton,  // footer Settings (compact icon when disarmed)
  Other,  // anything else, e.g. status bar
};

std::optional<hid_v2::Action> actionFor(Target target);

struct RemoteState {
  Phase phase = Phase::Booting;
  bool bonded = false;
  bool linkUsable = false;   // link up, neutral report accepted this epoch
  bool pwaVerified = false;  // operator confirmed the PWA this epoch
  bool armed = false;
  bool busy = false;         // one local attempt in flight
  std::optional<hid_v2::Action> inFlight;  // which button's attempt is in flight
  bool uncertain = false;    // outcome unknown; cleared only by neutralization + operator check
  bool operatorCheckReady = false;  // uncertain, but a neutral report went through: operator may confirm
  bool holdActive = false;
  std::uint64_t holdStartMs = 0;
  std::optional<Target> pressed;  // button being pressed, for press styling
  Feedback feedback = Feedback::None;
  DisplayState display = DisplayState::Bright;
  std::string diagnosticCode;  // safe local code, only in InitFailed
  std::uint32_t epoch = 0;
  Route route = Route::None;
  std::optional<int> batteryPercent;  // nullopt: no reading, shown as unavailable
  Settings settings;  // validated preferences; loaded at start, never holds link or bond data
};

struct Eligibility {
  bool unlock = false;  // a disarmed hold may start
  bool action = false;  // armed buttons may start a press
  bool footer = false;  // Dim / Settings taps
};

struct GestureResult {
  enum class Kind : std::uint8_t { None, Unlock, Fire, Tap };
  Kind kind = Kind::None;
  hid_v2::Action action = hid_v2::Action::AddPointA;
  Target target = Target::None;  // the footer target of a Tap
};

// Pointer identity, original target and monotonic time. A completed hold or a press
// is only reported on a release inside the original target; drag-out, a second
// pointer, a context cancel or a duplicate release never produce a result.
class GestureTracker {
 public:
  explicit GestureTracker(std::uint32_t holdMs) : holdMs_(holdMs) {}

  void onDown(int pointerId, Target target, std::uint64_t nowMs, Eligibility eligibility);
  void onMove(int pointerId, Target target);
  GestureResult onUp(int pointerId, Target target, std::uint64_t nowMs);
  void onCancel(int pointerId);
  // Link, context, navigation, dim, wake, lock: cancel the live gesture; its release is swallowed.
  void cancelActive();
  // Consume a pointer entirely (wake touch): nothing it does may act.
  void swallow(int pointerId);

  bool unlockActive() const { return active_ && mode_ == Mode::Unlock; }
  std::uint64_t startMs() const { return startMs_; }
  std::optional<Target> pressedTarget() const;

 private:
  enum class Mode : std::uint8_t { Unlock, Press };
  void cancelLive();
  bool swallowed(int pointerId) const;

  std::uint32_t holdMs_;
  bool active_ = false;
  Mode mode_ = Mode::Unlock;
  int id_ = 0;
  Target origin_ = Target::None;
  std::uint64_t startMs_ = 0;
  std::vector<int> swallowed_;
};

}  // namespace padel::core
