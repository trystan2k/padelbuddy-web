// NvsSettingsStore over a fake KvStore, alone and driving the real controller.

#include "adapters/nvs_settings_store.h"

#include "adapters/settings_codec.h"
#include "fake_kv_store.h"
#include "support/harness.h"

#include <memory>

using namespace padel;
using namespace padel::testing;
using firmware::KvOpenStatus;
using firmware::NvsSettingsStore;
using Call = FakeHidCall::Kind;

namespace {

int F(Feedback f) { return static_cast<int>(f); }

core::StoredSettings record(const char* locale = "en") {
  core::StoredSettings r = core::toStored(core::defaultSettings());
  r.locale = locale;
  return r;
}

// Controller on the NVS store: the Harness without its in-memory settings store.
struct Rig {
  sim::ManualClock clock;
  sim::MemoryBondStore bonds;
  sim::RecordingDisplayPower power;
  sim::FakeHidTransport hid;
  FakeKvStore kv;
  NvsSettingsStore store{kv};
  std::unique_ptr<application::RemoteController> controller;

  Rig() { open(); }
  void open() {
    store.open();
    controller = std::make_unique<application::RemoteController>(
        clock, hid, bonds, store, power, application::RemoteControllerConfig::fromDesignTokens());
    hid.setSink([this](const TransportEvent& e) { controller->onTransport(e); });
    controller->start();
    controller->onTransport(event(TransportEvent::Kind::Initialized));
  }
  // Power cycle: uncommitted data goes, a new controller loads what is durable.
  void reboot() {
    kv.restart();
    hid.clearCalls();
    open();
  }
  const core::RemoteState& state() const { return controller->state(); }
};

}  // namespace

TEST("first boot: nothing stored gives defaults and zero writes") {
  Rig r;
  CHECK(r.state().settings == core::defaultSettings());
  CHECK(r.kv.writes.empty());
  CHECK_EQ(r.kv.commits, 0);
}

TEST("corrupt blob plus a bond: defaults, bond kept, never forgotten, nothing written") {
  Rig r;
  r.bonds.save("peer-ipad-1");
  r.kv.seed("settings", "v5", {1, 2, 3, 4, 5});
  r.reboot();
  CHECK(r.state().settings == core::defaultSettings());
  CHECK(r.bonds.bonded().has_value());
  CHECK_EQ(r.bonds.forgets, 0);
  CHECK(r.state().phase == Phase::Reconnecting);
  CHECK(r.kv.writes.empty());
  CHECK_EQ(r.kv.commits, 0);
}

TEST("a blob with a valid CRC but another schema version loads to defaults") {
  Rig r;
  core::StoredSettings old = record("pt-BR");
  old.schemaVersion = 3;
  r.kv.seed("settings", "v5", *firmware::encodeSettings(old));
  r.reboot();
  CHECK(r.state().settings == core::defaultSettings());
  CHECK(r.kv.writes.empty());
}

TEST("one pick is exactly one set of settings/v5 plus one commit") {
  Rig r;
  r.controller->setBrightness(80);
  CHECK_EQ(r.kv.writes.size(), 1u);
  CHECK(r.kv.writes[0].ns == "settings" && r.kv.writes[0].key == "v5");
  CHECK_EQ(r.kv.commits, 1);
  r.controller->setBrightness(80);  // unchanged: no write
  CHECK_EQ(r.kv.writes.size(), 1u);
}

TEST("each locale and every pick survive a power cycle") {
  Rig r;
  r.controller->setBrightness(80);
  r.controller->setDimBrightness(25);
  r.controller->setDimTimeout(30);
  r.controller->setSleepTimeout(600);
  for (const char* tag : {"en", "pt-BR", "es-ES"}) {
    r.controller->changeLocale(tag);
    r.reboot();
    CHECK(r.state().settings.locale == tag);
  }
  CHECK_EQ(r.state().settings.brightnessPercent, 80);
  CHECK_EQ(r.state().settings.dimBrightnessPercent, 25);
  CHECK_EQ(r.state().settings.dimAfterSec, 30);
  CHECK_EQ(r.state().settings.sleepAfterSec, 600);
}

TEST("set or commit failure: save-failed toast, value kept this session, old one after restart") {
  for (const bool failCommit : {false, true}) {
    Rig r;
    r.controller->setBrightness(45);  // durable
    r.kv.failSet = !failCommit;
    r.kv.failCommit = failCommit;
    r.controller->setBrightness(80);
    CHECK_EQ(r.state().settings.brightnessPercent, 80);
    CHECK_EQ(F(r.state().feedback), F(Feedback::SaveFailed));
    r.kv.failSet = false;
    r.kv.failCommit = false;
    r.reboot();
    CHECK_EQ(r.state().settings.brightnessPercent, 45);
  }
}

TEST("an unreadable partition behaves like a missing blob") {
  Rig r;
  r.controller->setBrightness(80);
  r.kv.failGet = true;
  r.reboot();
  CHECK(r.state().settings == core::defaultSettings());
}

TEST("open failure: degraded store loads nothing and every save fails") {
  Rig r;
  r.kv.seed("settings", "v5", *firmware::encodeSettings(record("pt-BR")));
  r.kv.openStatus = KvOpenStatus::Failed;
  r.reboot();
  CHECK(r.store.degraded());
  CHECK(r.state().settings == core::defaultSettings());  // the valid blob is not read
  r.controller->setBrightness(80);
  CHECK_EQ(r.state().settings.brightnessPercent, 80);  // session only
  CHECK_EQ(F(r.state().feedback), F(Feedback::SaveFailed));
  CHECK(r.kv.writes.empty());
}

TEST("a recovered partition is usable, not degraded") {
  Rig r;
  r.kv.openStatus = KvOpenStatus::Recovered;
  r.reboot();
  CHECK(!r.store.degraded());
  r.controller->setBrightness(80);
  CHECK_EQ(r.kv.writes.size(), 1u);
}

TEST("a whole scripted session writes only settings/v5, each blob equal to the sanitized record") {
  Rig r;
  r.controller->operatorStartPairing();  // stub-style: fails, no write
  r.hid.clearCalls();
  const std::uint32_t pairingId = r.hid.lastPairingId();
  TransportEvent failed = event(TransportEvent::Kind::PairingFailed);
  failed.pairingId = pairingId;
  r.controller->onTransport(failed);
  r.controller->operatorCancelPairing();

  // A paired, armed run through the real flow, then picks and a locale change.
  r.controller->operatorStartPairing();
  TransportEvent ok = peerEvent(TransportEvent::Kind::PairingSucceeded, kPeer);
  ok.pairingId = r.hid.lastPairingId();
  r.controller->onTransport(ok);
  const auto neutral = r.hid.submissions().back();
  TransportEvent acc = event(TransportEvent::Kind::ReportAccepted);
  acc.epoch = neutral.epoch;
  acc.attemptId = neutral.attemptId;
  acc.stage = neutral.stage;
  r.controller->onTransport(acc);
  r.controller->operatorConfirmPwa();
  r.controller->onPointer({PointerEvent::Kind::Down, 1, Target::UnlockBar});
  r.clock.advance(900);
  r.controller->onPointer({PointerEvent::Kind::Up, 1, Target::UnlockBar});
  CHECK(r.state().armed);
  r.controller->onBattery(10);
  r.controller->setBrightness(80);
  r.controller->setSleepTimeout(600);
  r.controller->changeLocale("pt-BR");
  r.controller->onTransport(event(TransportEvent::Kind::LinkDown));

  CHECK_EQ(r.kv.writes.size(), 3u);
  core::Settings expect = core::defaultSettings();
  const std::int32_t step[3] = {0, 1, 2};
  for (const std::int32_t i : step) {
    const auto& w = r.kv.writes[static_cast<std::size_t>(i)];
    CHECK(w.ns == "settings" && w.key == "v5");
    const auto decoded = firmware::decodeSettings(w.value);
    CHECK(decoded.has_value());
    if (i == 0) expect.brightnessPercent = 80;
    if (i == 1) expect.sleepAfterSec = 600;
    if (i == 2) expect.locale = "pt-BR";
    CHECK(decoded && *decoded == core::toStored(expect));
  }
  for (const auto& w : r.kv.writes) {  // nothing but preferences: no peer, attempt or score bytes
    const std::string raw(w.value.begin(), w.value.end());
    CHECK(raw.find("peer") == std::string::npos);
  }
}

TEST_MAIN()
