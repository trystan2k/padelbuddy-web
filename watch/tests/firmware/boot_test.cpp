// Boot order and fault policy through BootSequence with the real controller and stub link.

#include <memory>
#include <string>
#include <vector>

#include "adapters/boot_sequence.h"
#include "adapters/nvs_settings_store.h"
#include "adapters/ram_bond_store.h"
#include "adapters/settings_codec.h"
#include "adapters/unavailable_hid_transport.h"
#include "fake_boot_deps.h"
#include "fake_kv_store.h"
#include "support/harness.h"
#include "ui/presenter/presenter.h"

using namespace padel;
using namespace padel::testing;
using firmware::BootReport;
using firmware::KvOpenStatus;
using Steps = std::vector<std::string>;

namespace {

struct Rig {
  sim::ManualClock clock;
  firmware::RamBondStore bonds;
  sim::RecordingDisplayPower power;
  FakeKvStore kv;
  firmware::NvsSettingsStore store{kv};
  FakeBootDeps deps{store};
  std::unique_ptr<application::RemoteController> controller;
  std::unique_ptr<firmware::UnavailableHidTransport> transport;

  Rig() {
    controller = std::make_unique<application::RemoteController>(
        clock, *hidAdapter(), bonds, store, power, application::RemoteControllerConfig::fromDesignTokens());
  }
  // The transport needs the controller as its sink and the controller needs the transport:
  // the sink is bound late, exactly as the composition root does it.
  firmware::UnavailableHidTransport* hidAdapter() {
    transport = std::make_unique<firmware::UnavailableHidTransport>(
        [this](const ports::TransportEvent& e) { controller->onTransport(e); });
    return transport.get();
  }
  BootReport boot() { return firmware::BootSequence::run(deps, *controller, *transport); }
  const core::RemoteState& state() const { return controller->state(); }
};

void seedLocale(Rig& r, const char* locale) {
  core::StoredSettings s = core::toStored(core::defaultSettings());
  s.locale = locale;
  r.kv.seed("settings", "v5", *firmware::encodeSettings(s));
}

}  // namespace

TEST("order: logging, storage, display, touch, PMIC, then the UI") {
  Rig r;
  r.boot();
  CHECK((r.deps.steps == Steps{"log", "storage", "display", "touch", "pmic", "ui"}));
  CHECK(r.deps.faults.empty());
}

TEST("settings are loaded before the UI is built, and the locale comes from NVS") {
  for (const char* locale : {"es-ES", "en", "pt-BR"}) {
    Rig r;
    seedLocale(r, locale);
    std::string localeAtUi;
    r.deps.onShowUi = [&] { localeAtUi = r.state().settings.locale; };
    r.boot();
    CHECK(localeAtUi == locale);
    CHECK(r.state().settings.locale == locale);
    CHECK_EQ(r.kv.writes.size(), 0u);  // loading never writes
  }
}

TEST("display failure: no UI, no controller start, no transport, never armed") {
  Rig r;
  r.deps.displayOk = false;
  const BootReport report = r.boot();
  CHECK(report.outcome == BootReport::Outcome::NoUi);
  CHECK((r.deps.steps == Steps{"log", "storage", "display"}));
  CHECK((r.deps.faults == Steps{"E-LCD01"}));
  CHECK_EQ(r.transport->initializeCalls(), 0);
  CHECK(r.state().phase == Phase::Booting);
  CHECK(!r.state().armed);
  CHECK(r.power.calls.empty());
}

TEST("touch failure: hwfail with E-TP01, disarmed, transport never initialized") {
  Rig r;
  r.deps.touchOk = false;
  const BootReport report = r.boot();
  CHECK(report.outcome == BootReport::Outcome::Ui);
  CHECK(r.state().phase == Phase::InitFailed);
  CHECK(r.state().diagnosticCode == "E-TP01");
  CHECK(!r.state().armed);
  CHECK_EQ(r.transport->initializeCalls(), 0);
  CHECK((r.deps.faults == Steps{"E-TP01"}));
}

TEST("the hwfail model shows E-TP01 in all three locales") {
  for (const char* locale : {"es-ES", "en", "pt-BR"}) {
    Rig r;
    seedLocale(r, locale);
    r.deps.touchOk = false;
    r.boot();
    const auto expected = i18n::format(i18n::parseLocale(locale), i18n::Key::StartupHardwareErrorCode,
                                       {{i18n::Placeholder::Code, "E-TP01"}});
    const ui::ViewModel view = ui::present(r.state(), ui::ViewContext{});
    CHECK(expected.has_value());
    CHECK(view.kind == ui::ViewModel::Kind::Message);
    CHECK(expected && view.message.body == *expected);
    CHECK(view.message.body.find("E-TP01") != std::string::npos);
  }
}

TEST("PMIC failure: boots to the pair screen with the battery unavailable") {
  Rig r;
  r.deps.pmicOk = false;
  r.boot();
  CHECK(r.state().phase == Phase::NoBond);
  CHECK(!r.state().batteryPercent.has_value());
  CHECK((r.deps.faults == Steps{"E-PM01"}));
  CHECK_EQ(r.transport->initializeCalls(), 1);
}

TEST("storage failure: defaults, degraded saves, boot continues") {
  Rig r;
  seedLocale(r, "pt-BR");
  r.kv.openStatus = KvOpenStatus::Failed;
  const BootReport report = r.boot();
  CHECK(report.storage == KvOpenStatus::Failed);
  CHECK((r.deps.faults == Steps{"E-NV01"}));
  CHECK(r.state().phase == Phase::NoBond);
  CHECK(r.state().settings == core::defaultSettings());
  r.controller->setBrightness(80);
  CHECK(r.state().feedback == Feedback::SaveFailed);
}

TEST("a recovered partition is logged once and boots normally") {
  Rig r;
  r.kv.openStatus = KvOpenStatus::Recovered;
  r.boot();
  CHECK((r.deps.faults == Steps{"E-NV01"}));
  CHECK(r.state().phase == Phase::NoBond);
}

TEST("the stub link reaches the pair screen; pairing fails with E-HID00 and nothing else is called") {
  Rig r;
  r.boot();
  CHECK(r.state().phase == Phase::NoBond);
  CHECK(!r.state().bonded);
  CHECK(!r.state().armed);
  r.controller->operatorStartPairing();
  CHECK(r.state().phase == Phase::PairFailed);
  CHECK_EQ(r.transport->initializeCalls(), 1);
  CHECK_EQ(r.transport->noopCalls(), 0);
  r.controller->operatorCancelPairing();
  CHECK(r.state().phase == Phase::NoBond);
  CHECK(!r.bonds.bonded().has_value());
}

TEST("the stub answers startPairing with PairingFailed E-HID00 and echoes the window id") {
  std::vector<ports::TransportEvent> seen;
  firmware::UnavailableHidTransport stub([&](const ports::TransportEvent& e) { seen.push_back(e); });
  stub.startPairing(7, 120000);
  CHECK_EQ(seen.size(), 1u);
  CHECK(seen[0].kind == ports::TransportEvent::Kind::PairingFailed);
  CHECK_EQ(seen[0].pairingId, 7u);
  CHECK(seen[0].code == "E-HID00");
  stub.initialize();
  CHECK(seen.back().kind == ports::TransportEvent::Kind::Initialized);
}

TEST_MAIN()
