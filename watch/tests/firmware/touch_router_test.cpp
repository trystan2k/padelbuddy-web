// TouchRouter: samples -> pointer events, read errors, wake touch through the controller.

#include <vector>

#include "adapters/touch_router.h"
#include "fake_touch_source.h"
#include "support/harness.h"

using namespace padel;
using namespace padel::testing;
using Kind = application::PointerEvent::Kind;

namespace {

struct Ev {
  Kind kind;
  int id;
  int x;
  int y;
  bool operator==(const Ev& o) const { return kind == o.kind && id == o.id && x == o.x && y == o.y; }
};

struct Rig {
  FakeTouchSource source;
  std::vector<Ev> events;
  firmware::TouchRouter router{[this](Kind k, int id, int x, int y) { events.push_back({k, id, x, y}); }};
  void poll() { router.poll(source); }
};

}  // namespace

TEST("no sample, no event") {
  Rig r;
  r.poll();
  r.poll();
  CHECK(r.events.empty());
  r.source.push({{1, 10, 20}});
  r.poll();
  r.poll();  // script empty again: the held finger stays held, nothing synthesized
  CHECK_EQ(r.events.size(), 1u);
}

TEST("one finger: Down, Move only when it moved, Up with the last position") {
  Rig r;
  r.source.push({{1, 10, 20}});
  r.source.push({{1, 10, 20}});
  r.source.push({{1, 12, 24}});
  r.source.push({});
  for (int i = 0; i < 4; ++i) r.poll();
  CHECK_EQ(r.events.size(), 3u);
  CHECK(r.events[0] == (Ev{Kind::Down, 1, 10, 20}));
  CHECK(r.events[1] == (Ev{Kind::Move, 1, 12, 24}));
  CHECK(r.events[2] == (Ev{Kind::Up, 1, 12, 24}));
  CHECK_EQ(r.router.activePointers(), 0u);
}

TEST("two fingers are tracked per touch id") {
  Rig r;
  r.source.push({{1, 10, 20}});
  r.source.push({{1, 10, 20}, {2, 100, 200}});
  r.source.push({{2, 100, 200}});
  r.source.push({});
  for (int i = 0; i < 4; ++i) r.poll();
  CHECK_EQ(r.events.size(), 4u);
  CHECK(r.events[0] == (Ev{Kind::Down, 1, 10, 20}));
  CHECK(r.events[1] == (Ev{Kind::Down, 2, 100, 200}));
  CHECK(r.events[2] == (Ev{Kind::Up, 1, 10, 20}));
  CHECK(r.events[3] == (Ev{Kind::Up, 2, 100, 200}));
}

TEST("a read error cancels every finger, emits no tap, and stays quiet until a clean release") {
  Rig r;
  r.source.push({{1, 10, 20}, {2, 100, 200}});
  r.source.pushError();
  r.source.push({{1, 10, 20}});  // still touching after the error: ignored
  r.source.push({{1, 11, 21}});
  r.source.push({});             // clean release
  r.source.push({{1, 30, 40}});  // a fresh touch works again
  for (int i = 0; i < 6; ++i) r.poll();
  CHECK_EQ(r.events.size(), 5u);
  CHECK(r.events[2].kind == Kind::Cancel && r.events[3].kind == Kind::Cancel);
  CHECK(r.events[4] == (Ev{Kind::Down, 1, 30, 40}));
  for (const Ev& e : r.events) CHECK(e.kind != Kind::Up);
}

TEST("an error with nothing down emits nothing") {
  Rig r;
  r.source.pushError();
  r.poll();
  CHECK(r.events.empty());
}

TEST("a wake touch while asleep reaches the controller and is swallowed") {
  Harness h;
  h.pairToArmed();
  h.clock.advance(300000);
  h.controller.tick();
  CHECK(h.state().display == core::DisplayState::Asleep);
  h.hid.clearCalls();

  Rig r;
  firmware::TouchRouter router([&](Kind k, int id, int, int) {
    h.controller.onPointer({k, id, Target::UnlockBar});  // the whole panel is the unlock bar here
  });
  r.source.push({{1, 5, 5}});
  router.poll(r.source);
  CHECK(h.state().display == core::DisplayState::Bright);
  CHECK(h.controller.wakeTouchActive());
  h.clock.advance(1200);  // held far past 900 ms
  r.source.push({{1, 5, 5}});
  router.poll(r.source);
  r.source.push({});
  router.poll(r.source);
  CHECK(!h.controller.wakeTouchActive());
  CHECK(!h.state().armed);  // swallowed: the wake touch never arms
  CHECK(h.hid.submissions().empty());
}

TEST_MAIN()
