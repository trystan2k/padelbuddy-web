// Settings persistence through the controller: load, picks, save faults, locale, bond isolation.

#include <memory>
#include <string>
#include <vector>

#include "support/harness.h"

using namespace padel;
using namespace padel::testing;
using core::SanitizeReason;
using Call = FakeHidCall::Kind;

namespace {
int F(Feedback f) { return static_cast<int>(f); }
}  // namespace

namespace {

// A second controller on the same stores and clock: a reboot of the same device.
struct Reboot {
  sim::FakeHidTransport hid;
  sim::RecordingDisplayPower power;
  application::RemoteController controller;
  explicit Reboot(Harness& h)
      : controller(h.clock, hid, h.bonds, h.settings, power, application::RemoteControllerConfig::fromDesignTokens()) {
    hid.setSink([this](const TransportEvent& e) { controller.onTransport(e); });
    controller.start();
    controller.onTransport(event(TransportEvent::Kind::Initialized));
  }
  const core::RemoteState& state() const { return controller.state(); }
};

core::StoredSettings record(const char* locale = "en") {
  core::StoredSettings r = core::toStored(core::defaultSettings());
  r.locale = locale;
  return r;
}

}  // namespace

TEST("first boot is Spanish with defaults and writes nothing") {
  Harness h;
  h.boot();
  CHECK(h.state().settings == core::defaultSettings());
  CHECK(h.state().settings.locale == "es-ES");
  CHECK_EQ(h.settings.writes, 0);
  CHECK_EQ(h.settings.saveAttempts, 0);
  CHECK(!h.settings.record.has_value());
}

TEST("each locale is restored across a controller restart") {
  for (const char* tag : {"es-ES", "en", "pt-BR"}) {
    Harness h;
    h.boot();
    h.controller.changeLocale(std::string(tag) == "en" ? "pt-BR" : "en");  // never the tag itself
    h.controller.changeLocale(tag);
    CHECK(h.state().settings.locale == tag);
    CHECK(h.settings.record && h.settings.record->locale == tag);
    Reboot again(h);
    CHECK(again.state().settings.locale == tag);
  }
}

TEST("a stored record is applied before the transport starts") {
  Harness h;
  h.settings.record = record("pt-BR");
  h.controller.start();
  CHECK(h.state().settings.locale == "pt-BR");
  CHECK_EQ(h.settings.writes, 0);  // load never writes back
}

TEST("corrupt record plus bond: defaults, host kept and reconnected, nothing forgotten") {
  Harness h;
  h.pairToMain();  // bonds the host
  h.settings.record = record("fr");
  h.settings.record->brightnessPercent = 999;
  h.settings.record->schemaVersion = 3;
  Reboot again(h);
  CHECK(again.state().settings == core::defaultSettings());
  CHECK(h.bonds.bonded().has_value());
  CHECK_EQ(h.bonds.forgets, 0);
  CHECK(again.state().phase == Phase::Reconnecting);
  CHECK_EQ(again.hid.count(Call::StartReconnect), 1u);
  CHECK_EQ(h.settings.writes, 0);
}

TEST("an unreadable record behaves like a missing one") {
  Harness h;
  h.settings.record = record("en");
  h.settings.failLoad = true;
  h.boot();
  CHECK(h.state().settings == core::defaultSettings());
  CHECK_EQ(h.settings.writes, 0);
}

TEST("every pick persists and survives a restart") {
  Harness h;
  h.boot();
  h.controller.setBrightness(80);
  h.controller.setDimBrightness(25);
  h.controller.setDimTimeout(30);
  h.controller.setSleepTimeout(600);
  h.controller.changeLocale("pt-BR");
  CHECK_EQ(h.settings.writes, 5);
  CHECK(h.settings.record.has_value());
  CHECK_EQ(h.settings.record->schemaVersion, 5);
  CHECK(h.settings.record->preferredMode == "HID");
  Reboot again(h);
  const auto& s = again.state().settings;
  CHECK_EQ(s.brightnessPercent, 80);
  CHECK_EQ(s.dimBrightnessPercent, 25);
  CHECK_EQ(s.dimAfterSec, 30);
  CHECK_EQ(s.sleepAfterSec, 600);
  CHECK(s.locale == "pt-BR");
}

TEST("save failure keeps the value this session, toasts, and a restart returns the old one") {
  Harness h;
  h.boot();
  h.controller.setBrightness(45);  // persisted
  h.settings.failSave = true;
  h.controller.setBrightness(80);
  CHECK_EQ(h.state().settings.brightnessPercent, 80);
  CHECK_EQ(F(h.state().feedback), F(Feedback::SaveFailed));
  CHECK_EQ(h.settings.writes, 1);
  h.clock.advance(1500);  // motion.toast
  h.controller.tick();
  CHECK_EQ(F(h.state().feedback), F(Feedback::None));
  h.settings.failSave = false;
  Reboot again(h);
  CHECK_EQ(again.state().settings.brightnessPercent, 45);
}

TEST("a save-failure toast gives way to the persistent uncertain notice, not to nothing") {
  for (const bool viaLocale : {false, true}) {
    Harness h;
    h.pairToArmed();
    h.tap(Target::ButtonAPlus);
    h.accept(h.lastSubmit());  // down
    h.clock.advance(40);
    h.controller.tick();
    h.reject(h.lastSubmit());  // release rejected: the outcome is unknown
    CHECK(h.state().uncertain);
    CHECK_EQ(F(h.state().feedback), F(Feedback::Uncertain));
    h.settings.failSave = true;
    if (viaLocale) {
      h.controller.changeLocale("en");
    } else {
      h.controller.setBrightness(80);
    }
    CHECK_EQ(F(h.state().feedback), F(Feedback::SaveFailed));
    h.clock.advance(1500);  // motion.toast
    h.controller.tick();
    CHECK_EQ(F(h.state().feedback), F(Feedback::Uncertain));
    CHECK(h.state().uncertain);
    // Once the operator clears the uncertainty, a later toast expires to nothing.
    h.accept(h.lastSubmit());  // recovery neutral
    h.controller.operatorConfirmPwa();
    CHECK(!h.state().uncertain);
    h.controller.setDimBrightness(25);
    CHECK_EQ(F(h.state().feedback), F(Feedback::SaveFailed));
    h.clock.advance(1500);
    h.controller.tick();
    CHECK_EQ(F(h.state().feedback), F(Feedback::None));
  }
}

TEST("failNextSave fails exactly one write") {
  Harness h;
  h.boot();
  h.settings.failNextSave = true;
  h.controller.setDimTimeout(30);
  CHECK_EQ(F(h.state().feedback), F(Feedback::SaveFailed));
  h.controller.setDimTimeout(15);
  CHECK_EQ(h.settings.writes, 1);
  CHECK_EQ(h.settings.record->dimAfterSec, 15);
}

TEST("disabled, unchanged, off-list and unsupported picks make no write") {
  Harness h;
  h.boot();
  h.controller.setBrightness(60);        // unchanged
  h.controller.setBrightness(77);        // not an option
  h.controller.setDimBrightness(40);     // fine: 40 < 60
  CHECK_EQ(h.settings.writes, 1);
  h.controller.setBrightness(30);        // 30 <= dim 40: disabled
  h.controller.setDimBrightness(60);     // not an option
  h.controller.setSleepTimeout(0);       // Never is always disabled
  h.controller.setSleepTimeout(120);     // 120 > dim timeout 60: allowed
  CHECK_EQ(h.settings.writes, 2);
  h.controller.setDimTimeout(120);       // 120 >= sleep 120: disabled
  h.controller.setSleepTimeout(60);      // below dim timeout
  h.controller.changeLocale("fr");
  h.controller.changeLocale("es-ES");    // unchanged
  CHECK_EQ(h.settings.writes, 2);
  CHECK_EQ(h.settings.saveAttempts, 2);  // not one attempt for any rejected pick, failed or not
  CHECK_EQ(h.state().settings.brightnessPercent, 60);
  CHECK_EQ(h.state().settings.dimAfterSec, 60);
  CHECK_EQ(F(h.state().feedback), F(Feedback::None));
}

TEST("forget host keeps the locale and the preferences") {
  Harness h;
  h.pairToMain();
  h.controller.changeLocale("en");
  h.controller.setBrightness(100);
  const auto writes = h.settings.writes;
  h.controller.operatorForgetHost(true);
  CHECK(!h.bonds.bonded());
  CHECK(h.state().settings.locale == "en");
  CHECK_EQ(h.state().settings.brightnessPercent, 100);
  CHECK_EQ(h.settings.writes, writes);
  CHECK_EQ(h.settings.saveAttempts, writes);  // forgetting a host never touches the settings store
  Reboot again(h);
  CHECK(again.state().settings.locale == "en");
}

TEST("settings picks never touch the bond or the link") {
  Harness h;
  h.pairToMain();
  const auto calls = h.hid.calls().size();
  h.controller.setBrightness(30);
  h.controller.changeLocale("pt-BR");
  CHECK_EQ(h.bonds.forgets, 0);
  CHECK(h.bonds.bonded().has_value());
  CHECK_EQ(h.hid.calls().size(), calls);
}

TEST("locale change while armed disarms and cancels the gesture") {
  Harness h;
  h.pairToArmed();
  CHECK(h.state().armed);
  h.down(Target::ButtonAPlus, 1);
  h.controller.changeLocale("en");
  CHECK(!h.state().armed);
  h.up(Target::ButtonAPlus, 1);
  CHECK(h.hid.submissions().size() == 1u);  // only the Ready neutral from pairing
}

TEST("locale change mid-attempt: one down, one neutral release, identical bytes in every locale") {
  std::vector<std::vector<hid_v2::Report>> traces;
  for (const char* tag : {"es-ES", "en", "pt-BR"}) {
    Harness h;
    h.pairToArmed();
    h.hid.clearCalls();
    h.tap(Target::ButtonAPlus);
    CHECK(h.state().busy);
    h.controller.changeLocale(std::string(tag) == "es-ES" ? "en" : tag);
    h.controller.changeLocale(tag);
    CHECK(!h.state().armed);
    CHECK(h.state().settings.locale == tag);
    h.accept(h.lastSubmit());  // down
    h.clock.advance(40);
    h.controller.tick();
    h.accept(h.lastSubmit());  // release
    const auto subs = h.hid.submissions();
    CHECK_EQ(Harness::downCount(subs), 1u);
    CHECK_EQ(subs.size(), 2u);
    CHECK(subs.back().report == hid_v2::kNeutralReleaseReport);
    CHECK_EQ(F(h.state().feedback), F(Feedback::Sent));
    CHECK(!h.state().busy);
    std::vector<hid_v2::Report> bytes;
    for (const auto& s : subs) bytes.push_back(s.report);
    traces.push_back(bytes);
  }
  CHECK(traces[0] == traces[1]);
  CHECK(traces[1] == traces[2]);
}

TEST("sanitize reasons are reported for a mixed bad record") {
  core::StoredSettings r = record("en");
  r.dimAfterSec = 7;
  const auto s = core::sanitize(&r);
  CHECK_EQ(s.reasons.size(), 1u);
  CHECK(s.reasons[0] == SanitizeReason::DimTimeout);
}

TEST_MAIN()
