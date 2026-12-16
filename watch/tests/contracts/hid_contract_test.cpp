// HID v2 report contract as the controller sees it: bytes come from the shared fixtures.

#include <set>

#include "hid_v2_fixtures.h"
#include "support/harness.h"

using namespace padel::testing;

static_assert(hid_v2::kReportLength == 8, "boot keyboard report");
static_assert(hid_v2::kFixtures.size() == 4, "exactly four intentions");

TEST("fixtures: boot keyboard shape, no modifiers, distinct usages, no global Undo") {
  std::set<std::uint8_t> usages;
  for (const auto& f : hid_v2::kFixtures) {
    CHECK_EQ(f.downReport[0], 0);  // modifiers
    CHECK_EQ(f.downReport[1], 0);  // reserved
    CHECK_EQ(f.downReport[2], f.usage);
    for (std::size_t i = 3; i < hid_v2::kReportLength; ++i) {
      CHECK_EQ(f.downReport[i], 0);
    }
    CHECK(f.usage != 0x18);  // U
    usages.insert(f.usage);
  }
  CHECK_EQ(usages.size(), 4u);
  for (std::size_t i = 0; i < hid_v2::kReportLength; ++i) {
    CHECK_EQ(hid_v2::kNeutralReleaseReport[i], 0);
  }
}

TEST("controller emits exactly the fixture bytes, in fixture order of buttons") {
  const Target buttons[4] = {Target::ButtonAPlus, Target::ButtonAMinus, Target::ButtonBPlus,
                             Target::ButtonBMinus};
  Harness h;
  h.pairToArmed();
  for (int i = 0; i < 4; ++i) {
    const auto calls = h.sendAction(buttons[i]);
    CHECK_EQ(calls.size(), 2u);
    CHECK(calls[0].report == hid_v2::kFixtures[i].downReport);
    CHECK(calls[1].report == hid_v2::kNeutralReleaseReport);
  }
}

TEST("no business ACK: nothing the controller exposes models a score or an acknowledgement") {
  Harness h;
  h.pairToArmed();
  h.sendAction(Target::ButtonAPlus);
  // "Sent" means both reports were accepted by the local link, nothing more.
  CHECK(h.state().feedback == Feedback::Sent);
  CHECK(h.state().phase == Phase::Main);
}

TEST_MAIN()
