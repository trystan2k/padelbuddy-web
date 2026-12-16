// Pointer gesture reducer: identity, target, monotonic time. No transport.

#include "core/remote_state.h"
#include "support/test.h"

using namespace padel::core;
using Kind = GestureResult::Kind;

namespace {
constexpr Eligibility kUnlockOnly{true, false};
constexpr Eligibility kActionOnly{false, true};
constexpr std::uint32_t kHold = 900;
}  // namespace

TEST("hold: 899 ms does not unlock, 900 and more do") {
  for (const std::uint64_t held : {0u, 1u, 899u}) {
    GestureTracker g(kHold);
    g.onDown(1, Target::UnlockBar, 1000, kUnlockOnly);
    CHECK_EQ(static_cast<int>(g.onUp(1, Target::UnlockBar, 1000 + held).kind), static_cast<int>(Kind::None));
  }
  for (const std::uint64_t held : {900u, 901u, 5000u}) {
    GestureTracker g(kHold);
    g.onDown(1, Target::UnlockBar, 1000, kUnlockOnly);
    CHECK_EQ(static_cast<int>(g.onUp(1, Target::UnlockBar, 1000 + held).kind), static_cast<int>(Kind::Unlock));
  }
}

TEST("hold: drag out and back, release elsewhere, cancel, second pointer never unlock") {
  {
    GestureTracker g(kHold);
    g.onDown(1, Target::UnlockBar, 0, kUnlockOnly);
    g.onMove(1, Target::Other);
    g.onMove(1, Target::UnlockBar);
    CHECK_EQ(static_cast<int>(g.onUp(1, Target::UnlockBar, 2000).kind), static_cast<int>(Kind::None));
  }
  {
    GestureTracker g(kHold);
    g.onDown(1, Target::UnlockBar, 0, kUnlockOnly);
    CHECK_EQ(static_cast<int>(g.onUp(1, Target::Other, 2000).kind), static_cast<int>(Kind::None));
  }
  {
    GestureTracker g(kHold);
    g.onDown(1, Target::UnlockBar, 0, kUnlockOnly);
    g.cancelActive();
    CHECK_EQ(static_cast<int>(g.onUp(1, Target::UnlockBar, 2000).kind), static_cast<int>(Kind::None));
  }
  {
    GestureTracker g(kHold);
    g.onDown(1, Target::UnlockBar, 0, kUnlockOnly);
    g.onDown(2, Target::UnlockBar, 100, kUnlockOnly);  // second pointer cancels both
    CHECK_EQ(static_cast<int>(g.onUp(1, Target::UnlockBar, 2000).kind), static_cast<int>(Kind::None));
    CHECK_EQ(static_cast<int>(g.onUp(2, Target::UnlockBar, 2000).kind), static_cast<int>(Kind::None));
    // After both released a fresh hold works again.
    g.onDown(3, Target::UnlockBar, 5000, kUnlockOnly);
    CHECK_EQ(static_cast<int>(g.onUp(3, Target::UnlockBar, 5900).kind), static_cast<int>(Kind::Unlock));
  }
}

TEST("hold: duplicate release and an ineligible start do nothing") {
  GestureTracker g(kHold);
  g.onDown(1, Target::UnlockBar, 0, kUnlockOnly);
  CHECK_EQ(static_cast<int>(g.onUp(1, Target::UnlockBar, 1000).kind), static_cast<int>(Kind::Unlock));
  CHECK_EQ(static_cast<int>(g.onUp(1, Target::UnlockBar, 1100).kind), static_cast<int>(Kind::None));
  g.onDown(2, Target::UnlockBar, 0, Eligibility{});
  CHECK_EQ(static_cast<int>(g.onUp(2, Target::UnlockBar, 5000).kind), static_cast<int>(Kind::None));
}

TEST("press: one release inside the original button fires one action") {
  GestureTracker g(kHold);
  g.onDown(1, Target::ButtonBMinus, 0, kActionOnly);
  CHECK(g.pressedTarget().has_value());
  const auto r = g.onUp(1, Target::ButtonBMinus, 30);
  CHECK_EQ(static_cast<int>(r.kind), static_cast<int>(Kind::Fire));
  CHECK_EQ(static_cast<int>(r.action), static_cast<int>(hid_v2::Action::RemovePointB));
  CHECK_EQ(static_cast<int>(g.onUp(1, Target::ButtonBMinus, 40).kind), static_cast<int>(Kind::None));
}

TEST("press: card, other button, drag out, cancel and multitouch never fire") {
  const struct { Target downOn; Target upOn; bool drag; bool cancel; } cases[] = {
      {Target::Card, Target::Card, false, false},
      {Target::ButtonAPlus, Target::ButtonBPlus, false, false},
      {Target::ButtonAPlus, Target::ButtonAPlus, true, false},
      {Target::ButtonAPlus, Target::ButtonAPlus, false, true},
  };
  for (const auto& c : cases) {
    GestureTracker g(kHold);
    g.onDown(1, c.downOn, 0, kActionOnly);
    if (c.drag) {
      g.onMove(1, Target::Other);
      g.onMove(1, c.downOn);
    }
    if (c.cancel) {
      g.cancelActive();
    }
    CHECK_EQ(static_cast<int>(g.onUp(1, c.upOn, 30).kind), static_cast<int>(Kind::None));
  }
  GestureTracker g(kHold);
  g.onDown(1, Target::ButtonAPlus, 0, kActionOnly);
  g.onDown(2, Target::ButtonBPlus, 5, kActionOnly);
  CHECK_EQ(static_cast<int>(g.onUp(1, Target::ButtonAPlus, 30).kind), static_cast<int>(Kind::None));
  CHECK_EQ(static_cast<int>(g.onUp(2, Target::ButtonBPlus, 30).kind), static_cast<int>(Kind::None));
}

TEST("swallowed pointer (wake touch) never acts") {
  GestureTracker g(kHold);
  g.swallow(7);
  g.onDown(7, Target::ButtonAPlus, 0, kActionOnly);
  CHECK_EQ(static_cast<int>(g.onUp(7, Target::ButtonAPlus, 30).kind), static_cast<int>(Kind::None));
}

TEST("each button maps to its own action") {
  CHECK_EQ(static_cast<int>(*actionFor(Target::ButtonAPlus)), static_cast<int>(hid_v2::Action::AddPointA));
  CHECK_EQ(static_cast<int>(*actionFor(Target::ButtonAMinus)), static_cast<int>(hid_v2::Action::RemovePointA));
  CHECK_EQ(static_cast<int>(*actionFor(Target::ButtonBPlus)), static_cast<int>(hid_v2::Action::AddPointB));
  CHECK_EQ(static_cast<int>(*actionFor(Target::ButtonBMinus)), static_cast<int>(hid_v2::Action::RemovePointB));
  CHECK(!actionFor(Target::Card));
  CHECK(!actionFor(Target::UnlockBar));
}

TEST_MAIN()
