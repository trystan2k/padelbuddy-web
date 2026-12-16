// BatteryMonitor over a fake PMIC: unavailable is never a number; read-only bus.

#include <optional>
#include <vector>

#include "adapters/battery_monitor.h"
#include "fake_pmic.h"
#include "support/harness.h"

using namespace padel;
using namespace padel::testing;

namespace {

struct Rig {
  FakePmic pmic;
  std::vector<std::optional<int>> reports;
  firmware::BatteryMonitor monitor{pmic, [this](std::optional<int> p) { reports.push_back(p); }};
};

}  // namespace

TEST("battery present at 82 % reports 82") {
  Rig r;
  r.pmic.battery(82);
  CHECK(r.monitor.read() == std::optional<int>(82));
  r.monitor.poll();
  CHECK_EQ(r.reports.size(), 1u);
  CHECK(r.reports[0] == std::optional<int>(82));
}

TEST("absent battery, bus error and 255 / 101 all read as unavailable") {
  Rig r;
  r.pmic.noBattery();
  CHECK(!r.monitor.read().has_value());
  r.pmic.battery(255);
  CHECK(!r.monitor.read().has_value());
  r.pmic.battery(101);
  CHECK(!r.monitor.read().has_value());
  r.pmic.battery(100);
  CHECK(r.monitor.read() == std::optional<int>(100));
  r.pmic.battery(0);
  CHECK(r.monitor.read() == std::optional<int>(0));
  r.pmic.busError = true;
  CHECK(!r.monitor.read().has_value());
}

TEST("only changes are reported; the first reading always is") {
  Rig r;
  r.pmic.noBattery();
  r.monitor.poll();
  r.monitor.poll();
  CHECK_EQ(r.reports.size(), 1u);
  CHECK(!r.reports[0].has_value());
  r.pmic.battery(50);
  r.monitor.poll();
  r.monitor.poll();
  CHECK_EQ(r.reports.size(), 2u);
}

TEST("tick polls once, then every 5 s") {
  Rig r;
  r.pmic.battery(70);
  r.monitor.tick(1000);
  r.pmic.battery(60);
  r.monitor.tick(5999);
  CHECK_EQ(r.reports.size(), 1u);
  r.monitor.tick(6000);
  CHECK_EQ(r.reports.size(), 2u);
  CHECK(r.reports[1] == std::optional<int>(60));
}

TEST("crossing 15 % raises one battery.low toast; unavailable raises none") {
  Harness h;
  h.boot();
  FakePmic pmic;
  firmware::BatteryMonitor monitor(pmic, [&](std::optional<int> p) { h.controller.onBattery(p); });
  pmic.battery(40);
  monitor.poll();
  CHECK(h.state().feedback == Feedback::None);
  pmic.battery(15);
  monitor.poll();
  CHECK(h.state().feedback == Feedback::BatteryLow);
  h.clock.advance(1500);
  h.controller.tick();
  pmic.battery(14);
  monitor.poll();
  CHECK(h.state().feedback == Feedback::None);  // already low: no second toast
  pmic.busError = true;
  monitor.poll();
  CHECK(!h.state().batteryPercent.has_value());  // shown as unavailable, never invented
}

TEST("the monitor only ever reads the two documented registers") {
  Rig r;
  r.pmic.battery(82);
  r.monitor.poll();
  r.pmic.noBattery();
  r.monitor.poll();
  for (const std::uint8_t reg : r.pmic.reads) {
    CHECK(reg == firmware::kPmicStatus1Reg || reg == firmware::kPmicBatteryPercentReg);
  }
  CHECK(!r.pmic.reads.empty());
}

TEST_MAIN()
