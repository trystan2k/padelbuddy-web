// HID-only evidence on the real BLE adapter: every report that reaches the radio is a shared
// hid_v2 vector in every locale, a stored sync preference never changes the build's mode, the
// settings list never shows score or history, and forgetting the host keeps the preferences.

#include <string>
#include <vector>

#include "ble_hid_rig.h"
#include "core/settings.h"
#include "support/test.h"
#include "ui/presenter/presenter.h"

using namespace padel;
using namespace padel::testing;
using core::Feedback;
using core::Phase;
using core::Target;
using i18n::Key;
using i18n::Locale;

namespace {

struct LocaleCase {
  const char* tag;
  Locale locale;
};
constexpr LocaleCase kLocales[] = {
    {core::kLocaleSpanish, Locale::EsES}, {core::kLocaleEnglish, Locale::En}, {core::kLocalePortuguese, Locale::PtBR}};

constexpr Target kButtons[4] = {Target::ButtonAPlus, Target::ButtonAMinus, Target::ButtonBPlus, Target::ButtonBMinus};

std::string up(Locale l, Key k) { return i18n::rawText(l, k); }

}  // namespace

TEST("every report the radio gets is a shared hid_v2 vector, in every locale") {
  for (const auto& lc : kLocales) {
    BleRig r;
    r.pairToMain();
    r.controller->changeLocale(lc.tag);
    r.arm();
    CHECK(r.state().armed);
    r.driver.sent.clear();
    r.trace.clear();

    std::vector<hid_v2::Report> expected;
    std::vector<std::string> expectedTrace;
    for (std::size_t i = 0; i < 4; ++i) {
      r.tap(kButtons[i]);
      r.driver.ackLast();  // the local link took the down report
      r.advance(40);
      r.tick();
      r.driver.ackLast();  // ... and the release
      CHECK(r.state().feedback == Feedback::Sent);
      CHECK(r.state().armed);
      expected.push_back(hid_v2::kFixtures[i].downReport);
      expected.push_back(hid_v2::kNeutralReleaseReport);
      expectedTrace.push_back(firmware::formatReportTrace(ports::ReportStage::Down, hid_v2::kFixtures[i].downReport));
      expectedTrace.push_back(firmware::formatReportTrace(ports::ReportStage::Up, hid_v2::kNeutralReleaseReport));
      r.advance(2000);  // let the sent toast end
      r.tick();
    }
    CHECK_EQ(r.driver.sent.size(), expected.size());
    for (std::size_t i = 0; i < r.driver.sent.size() && i < expected.size(); ++i) {
      CHECK(r.driver.sent[i].report == expected[i]);
      CHECK_EQ(r.driver.sent[i].report[0], 0);  // never a modifier
    }
    CHECK(r.trace == expectedTrace);
  }
}

TEST("the four down reports are distinct and the watch never sends anything else") {
  BleRig r;
  r.pairToArmed();
  r.driver.sent.clear();
  for (std::size_t i = 0; i < 4; ++i) {
    r.tap(kButtons[i]);
    r.driver.ackLast();
    r.advance(40);
    r.tick();
    r.driver.ackLast();
    r.advance(2000);
    r.tick();
  }
  std::vector<hid_v2::Report> downs;
  for (const auto& s : r.driver.sent) {
    bool known = s.report == hid_v2::kNeutralReleaseReport;
    for (const auto& f : hid_v2::kFixtures) {
      known = known || s.report == f.downReport;
    }
    CHECK(known);
    if (s.report != hid_v2::kNeutralReleaseReport) {
      downs.push_back(s.report);
    }
  }
  CHECK_EQ(downs.size(), 4u);
  for (std::size_t a = 0; a < downs.size(); ++a) {
    for (std::size_t b = a + 1; b < downs.size(); ++b) {
      CHECK(downs[a] != downs[b]);
    }
  }
}

TEST("HID-only build: a stored Automatic or Synchronized preference still runs as HID and writes nothing") {
  for (const char* mode : {"AUTOMATIC", "SYNCHRONIZED", "bogus"}) {
    BleRig r;
    core::StoredSettings stored = core::toStored(core::defaultSettings());
    stored.locale = core::kLocaleEnglish;
    stored.preferredMode = mode;
    r.settings.record = stored;
    r.boot();
    CHECK(r.state().settings.preferredMode == core::kModeHid);
    CHECK(r.state().settings.locale == core::kLocaleEnglish);  // the rest of the record is kept
    CHECK_EQ(r.settings.writes, 0);                            // loading never rewrites it
    CHECK_EQ(r.settings.saveAttempts, 0);
  }
}

TEST("HID-only settings list: remote only, no mode picker, no score or history, in every locale") {
  for (const auto& lc : kLocales) {
    BleRig r;
    r.pairToMain();
    r.controller->changeLocale(lc.tag);
    r.controller->openSettings();
    const ui::ViewModel vm = ui::present(r.state(), ui::ViewContext{});
    CHECK(vm.kind == ui::ViewModel::Kind::List);
    CHECK_EQ(vm.list.rows.size(), 10u);  // no Set history row
    CHECK(vm.list.rows[1].label == up(lc.locale, Key::SettingsMode));
    CHECK(vm.list.rows[1].value == up(lc.locale, Key::SettingsModeRemoteOnly));
    CHECK(vm.list.rows[1].command == ui::Command::OpenPage);  // the read-only Control mode page
    for (const auto& row : vm.list.rows) {
      for (const Key banned : {Key::MatchSets, Key::MatchGames, Key::MatchPoints, Key::MatchSetHistory,
                               Key::MatchNoHistory, Key::SyncReady, Key::ModeSynchronized,
                               Key::SettingsModeAutomatic, Key::SettingsModeSynchronized}) {
        CHECK(row.label != up(lc.locale, banned));
        CHECK(row.value != up(lc.locale, banned));
      }
    }
    // On that page only Remote only is selectable; Automatic and Synchronized are disabled.
    r.controller->openPage(core::Route::Mode);
    const ui::ViewModel mode = ui::present(r.state(), ui::ViewContext{});
    CHECK_EQ(mode.list.options.size(), 3u);
    CHECK(!mode.list.options[0].enabled && !mode.list.options[1].enabled);
    CHECK(mode.list.options[2].enabled && mode.list.options[2].selected);
    CHECK(mode.list.options[0].sublabel == up(lc.locale, Key::SettingsModeUnavailable));
    // The text a later picker shows for a disabled mode exists in the catalog of every locale.
    CHECK(!up(lc.locale, Key::SettingsModeUnavailable).empty());
  }
}

TEST("forget through the real adapter keeps language and display settings across a reboot") {
  BleRig r;
  r.pairToMain();
  r.controller->changeLocale(core::kLocalePortuguese);
  r.controller->setBrightness(100);
  r.controller->setDimTimeout(30);
  const auto record = r.settings.record;
  const int saves = r.settings.saveAttempts;

  r.controller->operatorForgetHost(true);
  CHECK(r.state().phase == Phase::NoBond);
  CHECK(!r.bonds.bonded().has_value());
  CHECK(r.settings.record == record);
  CHECK_EQ(r.settings.saveAttempts, saves);  // forgetting never touches the settings store

  r.reboot();
  CHECK(r.state().phase == Phase::NoBond);
  CHECK(r.state().settings.locale == core::kLocalePortuguese);
  CHECK_EQ(r.state().settings.brightnessPercent, 100);
  CHECK_EQ(r.state().settings.dimAfterSec, 30);
  CHECK(!r.driver.advertising);  // nothing to reconnect to, and no open advertising without a window
}

TEST_MAIN()
