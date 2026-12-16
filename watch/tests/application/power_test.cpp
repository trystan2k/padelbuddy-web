// Display power, inactivity deadlines, wake-touch eating and battery, on a fake clock.

#include <vector>

#include "support/harness.h"

using namespace padel;
using namespace padel::testing;
using core::DisplayState;
using core::Route;
using Call = FakeHidCall::Kind;
using PowerCall = sim::RecordingDisplayPower::Call;

namespace {

int F(Feedback f) { return static_cast<int>(f); }
int D(DisplayState d) { return static_cast<int>(d); }

// Reports of the downs submitted since `h.hid.clearCalls()`.
std::size_t downs(const Harness& h) { return Harness::downCount(h.hid.submissions()); }

// Armed controller whose last interaction is `now`; power log cleared.
void armed(Harness& h) {
  h.pairToArmed();
  h.hid.clearCalls();
  h.power.calls.clear();
}

}  // namespace

TEST("boot applies the stored brightness once, bright") {
  Harness h;
  h.boot();
  CHECK_EQ(h.power.calls.size(), 1u);
  CHECK(h.power.calls[0] == (PowerCall{DisplayState::Bright, 60}));
}

TEST("59 999 ms: a tap still scores; the dim timer counts from the last touch") {
  Harness h;
  armed(h);
  h.clock.advance(59999);
  h.controller.tick();
  CHECK_EQ(D(h.state().display), D(DisplayState::Bright));
  h.tap(Target::ButtonAPlus);
  CHECK_EQ(downs(h), 1u);
}

TEST("a Down at 60 000 ms only wakes: arm kept, nothing sent, next tap scores once") {
  Harness h;
  armed(h);
  h.clock.advance(60000);
  h.down(Target::ButtonAPlus, 1);  // no tick before the touch
  CHECK_EQ(D(h.state().display), D(DisplayState::Bright));
  CHECK(h.state().armed);
  CHECK(h.controller.wakeTouchActive());
  h.move(Target::ButtonAPlus, 1);
  h.clock.advance(30);
  h.up(Target::ButtonAPlus, 1);
  CHECK(!h.controller.wakeTouchActive());
  CHECK_EQ(downs(h), 0u);
  CHECK(h.hid.submissions().empty());
  h.tap(Target::ButtonAPlus);  // a separate touch, no hold needed
  CHECK_EQ(Harness::downCount(h.hid.submissions()), 1u);
  h.accept(h.lastSubmit());
  h.clock.advance(40);
  h.controller.tick();
  h.accept(h.lastSubmit());
  CHECK_EQ(h.hid.submissions().size(), 2u);  // exactly one down, one release
  CHECK(h.hid.submissions().back().report == hid_v2::kNeutralReleaseReport);
}

TEST("the tick dims at 60 000 ms keeping the arm, then power logs exactly Bright, Dimmed, Bright") {
  Harness h;
  armed(h);
  h.clock.advance(60000);
  h.controller.tick();
  CHECK_EQ(D(h.state().display), D(DisplayState::Dimmed));
  CHECK(h.state().armed);
  h.controller.tick();  // idempotent
  h.tap(Target::ButtonBPlus);
  CHECK_EQ(h.power.calls.size(), 2u);
  CHECK(h.power.calls[0] == (PowerCall{DisplayState::Dimmed, 15}));
  CHECK(h.power.calls[1] == (PowerCall{DisplayState::Bright, 60}));
}

TEST("dim while disarmed stays disarmed; manual Dim keeps the arm and starts the sleep interval") {
  Harness h;
  h.pairToMain();
  h.clock.advance(60000);
  h.controller.tick();
  CHECK_EQ(D(h.state().display), D(DisplayState::Dimmed));
  CHECK(!h.state().armed);

  Harness m;
  armed(m);
  m.clock.advance(50000);
  m.tap(Target::DimButton);  // manual Dim, counts as an interaction
  CHECK_EQ(D(m.state().display), D(DisplayState::Dimmed));
  CHECK(m.state().armed);
  m.clock.advance(299999);
  m.controller.tick();
  CHECK_EQ(D(m.state().display), D(DisplayState::Dimmed));  // 300 s from the Dim tap, not from boot
  m.clock.advance(1);
  m.controller.tick();
  CHECK_EQ(D(m.state().display), D(DisplayState::Asleep));
}

TEST("300 s sleeps and disarms; the wake touch is swallowed even held 900 ms on the bar") {
  Harness h;
  armed(h);
  h.clock.advance(299999);
  h.controller.tick();
  CHECK_EQ(D(h.state().display), D(DisplayState::Dimmed));
  h.clock.advance(1);
  h.controller.tick();
  CHECK_EQ(D(h.state().display), D(DisplayState::Asleep));
  CHECK(!h.state().armed);
  CHECK(h.power.calls.back() == (PowerCall{DisplayState::Asleep, 0}));

  h.hold(Target::UnlockBar, 1200);  // the wake touch itself, held far past 900 ms
  CHECK_EQ(D(h.state().display), D(DisplayState::Bright));
  CHECK(!h.state().armed);

  h.hold(Target::UnlockBar, 899);
  CHECK(!h.state().armed);
  h.hold(Target::UnlockBar, 900);
  CHECK(h.state().armed);
}

TEST("a hold longer than 900 ms after wake arms") {
  Harness h;
  armed(h);
  h.clock.advance(300000);
  h.controller.tick();
  h.tap(Target::UnlockBar);  // wake
  h.hold(Target::UnlockBar, 1500);
  CHECK(h.state().armed);
}

TEST("a touch exactly at the sleep deadline while dimmed wakes disarmed") {
  Harness h;
  armed(h);
  h.clock.advance(60000);
  h.controller.tick();
  CHECK_EQ(D(h.state().display), D(DisplayState::Dimmed));
  h.clock.advance(240000);  // exactly the sleep deadline, no tick
  h.down(Target::ButtonAPlus, 1);
  h.up(Target::ButtonAPlus, 1);
  CHECK_EQ(D(h.state().display), D(DisplayState::Bright));
  CHECK(!h.state().armed);
  CHECK(h.hid.submissions().empty());
  // Power: Dimmed, Asleep, Bright; the sleep was applied before the wake.
  CHECK_EQ(h.power.calls.size(), 3u);
  CHECK(h.power.calls[1] == (PowerCall{DisplayState::Asleep, 0}));
}

TEST("a second finger during the wake touch is swallowed too") {
  Harness h;
  armed(h);
  h.clock.advance(60000);
  h.controller.tick();
  h.down(Target::ButtonAPlus, 1);
  h.down(Target::ButtonBPlus, 2);
  CHECK(h.controller.wakeTouchActive());
  h.up(Target::ButtonBPlus, 2);
  CHECK(h.controller.wakeTouchActive());  // the first finger is still down
  h.up(Target::ButtonAPlus, 1);
  CHECK(!h.controller.wakeTouchActive());
  CHECK(h.hid.submissions().empty());
  h.tap(Target::ButtonAPlus);
  CHECK_EQ(downs(h), 1u);
}

TEST("dragging out and back during the wake touch sends nothing") {
  Harness h;
  armed(h);
  h.clock.advance(60000);
  h.controller.tick();
  h.down(Target::ButtonAPlus, 1);
  h.move(Target::Card, 1);
  h.move(Target::ButtonAPlus, 1);
  h.up(Target::ButtonAPlus, 1);
  CHECK(h.hid.submissions().empty());
  CHECK(h.state().armed);
}

TEST("link down while dimmed disarms with no power call and no forced wake") {
  Harness h;
  armed(h);
  h.clock.advance(60000);
  h.controller.tick();
  const auto power = h.power.calls.size();
  h.linkDown();
  CHECK(!h.state().armed);
  CHECK_EQ(D(h.state().display), D(DisplayState::Dimmed));
  CHECK_EQ(h.power.calls.size(), power);
  h.tap(Target::ButtonAPlus);  // wakes onto the disarmed, disconnected screen
  CHECK_EQ(D(h.state().display), D(DisplayState::Bright));
  CHECK(!h.state().linkUsable);
  CHECK(!h.state().armed);
  CHECK_EQ(h.hid.count(Call::StartReconnect), 1u);  // the one reconnect from the link loss
  CHECK_EQ(downs(h), 0u);                           // nothing replayed
}

TEST("sleep between the down and the release: the release is still submitted, feedback never wakes") {
  Harness h;
  h.pairToArmed();
  h.controller.setSleepTimeout(120);
  h.hid.clearCalls();
  h.tap(Target::ButtonAPlus);
  h.clock.advance(119990);
  h.accept(h.lastSubmit());  // down accepted inside the interval
  h.clock.advance(10);
  h.controller.tick();       // sleep fires; the release is not due yet
  CHECK_EQ(D(h.state().display), D(DisplayState::Asleep));
  CHECK(!h.state().armed);
  CHECK(h.state().busy);
  h.clock.advance(40);
  h.controller.tick();
  CHECK_EQ(h.hid.submissions().size(), 2u);
  CHECK(h.hid.submissions().back().report == hid_v2::kNeutralReleaseReport);
  h.accept(h.lastSubmit());
  CHECK_EQ(F(h.state().feedback), F(Feedback::Sent));
  CHECK_EQ(D(h.state().display), D(DisplayState::Asleep));  // the toast does not wake
}

TEST("transport events and feedback expiry never reset inactivity") {
  Harness h;
  armed(h);
  h.clock.advance(30000);
  h.linkError(-1);  // stale event, ignored
  h.controller.tick();
  h.clock.advance(30000);
  h.controller.tick();
  CHECK_EQ(D(h.state().display), D(DisplayState::Dimmed));
  h.controller.onBattery(80);  // a reading doesn't wake either
  CHECK_EQ(D(h.state().display), D(DisplayState::Dimmed));
}

TEST("a brightness change applies at once; a timer change moves the deadline") {
  Harness h;
  armed(h);
  h.controller.setBrightness(100);
  CHECK_EQ(h.power.calls.size(), 1u);
  CHECK(h.power.calls[0] == (PowerCall{DisplayState::Bright, 100}));
  h.controller.setBrightness(100);  // unchanged: no duplicate
  CHECK_EQ(h.power.calls.size(), 1u);

  h.controller.setDimTimeout(15);
  CHECK_EQ(h.controller.nextDeadlineMs().value(), h.clock.nowMs() + 15000);
  h.clock.advance(15000);
  h.controller.tick();
  CHECK_EQ(D(h.state().display), D(DisplayState::Dimmed));
  h.controller.setDimBrightness(25);
  CHECK(h.power.calls.back() == (PowerCall{DisplayState::Dimmed, 25}));
}

TEST("nextDeadlineMs includes the dim and sleep deadlines") {
  Harness h;
  h.boot();
  const auto start = h.clock.nowMs();
  CHECK_EQ(h.controller.nextDeadlineMs().value(), start + 60000);
  h.clock.advance(60000);
  h.controller.tick();
  CHECK_EQ(h.controller.nextDeadlineMs().value(), start + 300000);
  h.clock.advance(240000);
  h.controller.tick();
  CHECK(!h.controller.nextDeadlineMs().has_value());
}

TEST("sleep clears the Settings route; Settings from the footer disarms") {
  Harness h;
  armed(h);
  h.tap(Target::SettingsButton);
  CHECK(h.state().route == Route::Settings);
  CHECK(!h.state().armed);
  h.clock.advance(300000);
  h.controller.tick();
  CHECK(h.state().route == Route::None);
  CHECK_EQ(D(h.state().display), D(DisplayState::Asleep));
}

TEST("footer taps need a full tap inside the button") {
  Harness h;
  armed(h);
  h.down(Target::SettingsButton, 1);
  h.move(Target::Other, 1);
  h.up(Target::SettingsButton, 1);
  CHECK(h.state().route == Route::None);
  CHECK(h.state().armed);
  h.tap(Target::SettingsButton);
  CHECK(h.state().route == Route::Settings);
  h.controller.back();
  CHECK(h.state().route == Route::None);
  CHECK(!h.state().armed);  // back returns disarmed
}

TEST("Settings pages: open, back, lock") {
  Harness h;
  h.pairToMain();
  h.controller.openSettings();
  h.controller.openPage(Route::Language);
  CHECK(h.state().route == Route::Language);
  h.controller.back();
  CHECK(h.state().route == Route::Settings);
  h.controller.openPage(Route::Brightness);
  h.controller.lock();
  CHECK(h.state().route == Route::None);
  h.controller.openPage(Route::About);  // not from the main screen
  CHECK(h.state().route == Route::None);
}

TEST("Settings opens while reconnecting and link-lost, and keeps processing link events") {
  Harness h;
  h.pairToMain();
  h.linkDown();
  h.controller.openSettings();
  CHECK(h.state().route == Route::Settings);
  h.linkError();
  CHECK(h.state().phase == Phase::LinkLost);
  CHECK(h.state().route == Route::Settings);
  h.controller.back();
  CHECK(h.state().route == Route::None);

  Harness p;
  p.boot();
  p.controller.openSettings();  // no bond, nothing to show it over
  CHECK(p.state().route == Route::None);
}

TEST("battery: unavailable, low crossing toast once, recovery, priority") {
  Harness h;
  h.boot();
  CHECK(!h.state().batteryPercent.has_value());
  h.controller.onBattery(82);
  CHECK_EQ(*h.state().batteryPercent, 82);
  CHECK_EQ(F(h.state().feedback), F(Feedback::None));
  h.controller.onBattery(16);
  CHECK_EQ(F(h.state().feedback), F(Feedback::None));
  h.controller.onBattery(15);  // crosses into <= 15
  CHECK_EQ(F(h.state().feedback), F(Feedback::BatteryLow));
  h.clock.advance(1500);
  h.controller.tick();
  CHECK_EQ(F(h.state().feedback), F(Feedback::None));
  h.controller.onBattery(8);  // still low: no new toast
  CHECK_EQ(F(h.state().feedback), F(Feedback::None));
  h.controller.onBattery(std::nullopt);
  CHECK(!h.state().batteryPercent.has_value());
  CHECK_EQ(F(h.state().feedback), F(Feedback::None));
  h.controller.onBattery(40);  // recovery
  h.controller.onBattery(10);
  CHECK_EQ(F(h.state().feedback), F(Feedback::BatteryLow));
  h.controller.onBattery(250);  // clamped
  CHECK_EQ(*h.state().batteryPercent, 100);
}

TEST("battery toast yields to send feedback, and send feedback replaces it") {
  Harness h;
  armed(h);
  h.tap(Target::ButtonAPlus);
  h.controller.onBattery(82);
  h.controller.onBattery(8);
  CHECK(h.state().busy);
  CHECK_EQ(F(h.state().feedback), F(Feedback::BatteryLow));  // nothing else was showing
  h.accept(h.lastSubmit());
  h.clock.advance(40);
  h.controller.tick();
  h.accept(h.lastSubmit());
  CHECK_EQ(F(h.state().feedback), F(Feedback::Sent));

  Harness u;
  armed(u);
  u.tap(Target::ButtonAPlus);
  u.reject(u.lastSubmit());  // NotSent toast showing
  CHECK_EQ(F(u.state().feedback), F(Feedback::NotSent));
  u.controller.onBattery(82);
  u.controller.onBattery(8);
  CHECK_EQ(F(u.state().feedback), F(Feedback::NotSent));  // not overwritten
}

TEST("a battery reading survives a restart; the dim state does not") {
  Harness h;
  h.boot();
  h.controller.onBattery(55);
  h.controller.start();
  CHECK_EQ(*h.state().batteryPercent, 55);
  CHECK_EQ(D(h.state().display), D(DisplayState::Bright));
}

TEST("injected display events use the same transitions") {
  Harness h;
  armed(h);
  h.controller.onDisplay(DisplayEvent::Dim);
  CHECK(h.state().armed);
  CHECK(h.power.calls.back() == (PowerCall{DisplayState::Dimmed, 15}));
  h.controller.onDisplay(DisplayEvent::Sleep);
  CHECK(!h.state().armed);
  h.controller.onDisplay(DisplayEvent::Wake);
  CHECK(h.power.calls.back() == (PowerCall{DisplayState::Bright, 60}));
  CHECK_EQ(h.power.calls.size(), 3u);  // no duplicates
}

TEST_MAIN()
