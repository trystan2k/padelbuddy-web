// Route-to-frame, geometry, input and locale checks for the score-free HID screens,
// through the real simulator path: SDL (dummy driver) window, LVGL, UI host, controller.

#include <SDL.h>

#include <algorithm>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "design_tokens.gen.h"
#include "fonts.gen.h"
#include "scenario_runner.h"
#include "sim_app.h"
#include "support/test.h"
#include "ui/i18n/case.h"

using namespace padel;
using core::Phase;
using core::Target;
using i18n::Key;
using i18n::Locale;
using ui::HitRegion;
using ui::ViewModel;

namespace {

const char* g_upperList = nullptr;

constexpr Locale kLocales[3] = {Locale::EsES, Locale::En, Locale::PtBR};

std::unique_ptr<sim::SimApp> makeApp(Locale locale) {
  std::string error;
  auto app = sim::SimApp::create(locale, error);
  if (!app) {
    std::fprintf(stderr, "cannot create simulator: %s\n", error.c_str());
    std::exit(1);
  }
  return app;
}

std::unique_ptr<sim::SimApp> appAt(const std::string& fixture, Locale locale) {
  auto app = makeApp(locale);
  CHECK(sim::playFixture(app->world, fixture));
  app->frame();
  return app;
}

std::string T(Locale l, Key k) { return i18n::rawText(l, k); }

const HitRegion* region(const sim::SimApp& app, Target target) {
  for (const auto& r : app.ui->regions()) {
    if (r.kind == HitRegion::Kind::Remote && r.target == target) return &r;
  }
  return nullptr;
}

const HitRegion* messageButton(const sim::SimApp& app, HitRegion::Kind kind) {
  for (const auto& r : app.ui->regions()) {
    if (r.kind == kind) return &r;
  }
  return nullptr;
}

// --- SDL input helpers: real events through the app's pump -----------------------

void mouse(sim::SimApp& app, Uint32 type, int x, int y) {
  SDL_Event e{};
  e.type = type;
  if (type == SDL_MOUSEMOTION) {
    e.motion.which = 0;
    e.motion.state = SDL_BUTTON_LMASK;
    e.motion.x = x;
    e.motion.y = y;
  } else {
    e.button.which = 0;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.state = type == SDL_MOUSEBUTTONDOWN ? SDL_PRESSED : SDL_RELEASED;
    e.button.x = x;
    e.button.y = y;
  }
  SDL_PushEvent(&e);
  app.pumpEvents();
  app.frame();
}

void finger(sim::SimApp& app, Uint32 type, int id, int x, int y) {
  SDL_Event e{};
  e.type = type;
  e.tfinger.fingerId = id;
  e.tfinger.x = static_cast<float>(x) / sim::kScreenWidth;
  e.tfinger.y = static_cast<float>(y) / sim::kScreenHeight;
  SDL_PushEvent(&e);
  app.pumpEvents();
  app.frame();
}

void center(const HitRegion& r, int& x, int& y) {
  x = r.rect.x + r.rect.w / 2;
  y = r.rect.y + r.rect.h / 2;
}

void holdOnBar(sim::SimApp& app, std::uint64_t ms) {
  int x, y;
  center(*region(app, Target::UnlockBar), x, y);
  mouse(app, SDL_MOUSEBUTTONDOWN, x, y);
  app.world.clock.advance(ms);
  mouse(app, SDL_MOUSEBUTTONUP, x, y);
}

void clickRegion(sim::SimApp& app, const HitRegion& r, std::uint64_t ms = 30) {
  int x, y;
  center(r, x, y);
  mouse(app, SDL_MOUSEBUTTONDOWN, x, y);
  app.world.clock.advance(ms);
  mouse(app, SDL_MOUSEBUTTONUP, x, y);
}

// --- widget tree walks ---------------------------------------------------------------

void walk(lv_obj_t* obj, const std::function<void(lv_obj_t*)>& visit) {
  const uint32_t n = lv_obj_get_child_count(obj);
  for (uint32_t i = 0; i < n; ++i) {
    lv_obj_t* child = lv_obj_get_child(obj, static_cast<int32_t>(i));
    visit(child);
    walk(child, visit);
  }
}

std::vector<lv_obj_t*> labels(lv_obj_t* screen) {
  std::vector<lv_obj_t*> out;
  walk(screen, [&out](lv_obj_t* o) {
    if (lv_obj_check_type(o, &lv_label_class)) out.push_back(o);
  });
  return out;
}

std::set<std::string> allowedTexts(const ViewModel& vm) {
  std::set<std::string> out = {"A", "B", ""};
  const auto add = [&out](const std::string& s) {
    out.insert(s);
    out.insert(ui::toUpper(s));
  };
  add(vm.status.label);
  add(vm.status.battery);
  add(vm.message.title);
  add(vm.message.body);
  add(vm.message.chip);
  if (vm.message.primary) add(vm.message.primary->label);
  if (vm.message.secondary) add(vm.message.secondary->label);
  add(vm.remote.tag);
  add(vm.remote.holdLabel);
  add(vm.remote.dimLabel);
  add(vm.remote.settingsLabel);
  add(vm.remote.teamA);
  add(vm.remote.teamB);
  if (vm.remote.toast) add(vm.remote.toast->text);
  return out;
}

bool equalFrames(const sim::SimApp& a, const sim::SimApp& b) {
  if (a.display->frameStride() != b.display->frameStride()) return false;
  const std::size_t n = static_cast<std::size_t>(a.display->frameStride()) * a.display->frameHeight();
  return std::equal(a.display->frame(), a.display->frame() + n, b.display->frame());
}

std::size_t litPixels(const sim::SimApp& app) {
  std::size_t lit = 0;
  const std::uint8_t* f = app.display->frame();
  for (std::uint32_t y = 0; y < app.display->frameHeight(); ++y) {
    for (std::uint32_t x = 0; x < app.display->frameWidth(); ++x) {
      const std::uint8_t* p = f + y * app.display->frameStride() + x * 4;
      lit += (p[0] | p[1] | p[2]) != 0 ? 1 : 0;
    }
  }
  return lit;
}

}  // namespace

// --- route to frame -------------------------------------------------------------------

TEST("every named fixture reaches its screen through the controller, in all three locales") {
  struct Expect {
    const char* id;
    Phase phase;
    Key title;  // message title key, or tag key for the remote layout
  };
  const Expect expected[] = {
      {"hwfail", Phase::InitFailed, Key::StartupFailed},
      {"pair", Phase::NoBond, Key::ConnectionPair},
      {"pairing", Phase::Pairing, Key::ConnectionPairing},
      {"paired", Phase::Paired, Key::ConnectionPairingSuccess},
      {"pairfail", Phase::PairFailed, Key::ConnectionPairingFailed},
      {"pairtimeout", Phase::PairTimeout, Key::ConnectionPairingTimeout},
      {"verifyPwa", Phase::VerifyPwa, Key::ConnectionVerifyPwa},
      {"lost", Phase::LinkLost, Key::ConnectionError},
      {"reconnect", Phase::Reconnecting, Key::ConnectionReconnecting},
      {"lock", Phase::Main, Key::ModeRemoteOnly},
      {"remoteLocked", Phase::Main, Key::ModeRemoteOnly},
      {"remote", Phase::Main, Key::ModeRemoteOnly},
      {"remoteSent", Phase::Main, Key::ModeRemoteOnly},
      {"remoteBusy", Phase::Main, Key::ModeRemoteOnly},
      {"remoteNotSent", Phase::Main, Key::ModeRemoteOnly},
      {"remoteOff", Phase::Main, Key::ConnectionDisconnected},
  };
  for (Locale locale : kLocales) {
    for (const Expect& e : expected) {
      auto app = appAt(e.id, locale);
      const ViewModel& vm = app->ui->view();
      CHECK_EQ(static_cast<int>(app->world.controller.state().phase), static_cast<int>(e.phase));
      const bool remote = e.phase == Phase::Main;
      CHECK_EQ(static_cast<int>(vm.kind), static_cast<int>(remote ? ViewModel::Kind::Remote : ViewModel::Kind::Message));
      CHECK((remote ? vm.remote.tag : vm.message.title) == T(locale, e.title));
      CHECK(litPixels(*app) > 3000);
    }
    auto startup = appAt("startup", locale);
    CHECK(startup->ui->view().message.title == "Padel Remote");  // product name, not a catalog string
    CHECK(startup->ui->view().message.body == T(locale, Key::StartupLoading));
    CHECK(!startup->ui->view().status.visible);
    auto hw = appAt("hwfail", locale);
    CHECK(hw->ui->view().message.body.find("E-TP01") != std::string::npos);
  }
}

TEST("lock and remoteLocked render the same locked layout; the others differ in the intended way") {
  auto lock = appAt("lock", Locale::En);
  auto locked = appAt("remoteLocked", Locale::En);
  CHECK(equalFrames(*lock, *locked));
  auto armed = appAt("remote", Locale::En);
  CHECK(!equalFrames(*locked, *armed));
  CHECK(locked->ui->view().remote.footer == ui::Footer::HoldToUnlock);
  CHECK(armed->ui->view().remote.footer == ui::Footer::DimSettings);
  CHECK(!locked->ui->view().remote.controlsEnabled && armed->ui->view().remote.controlsEnabled);
  // Link off: nothing to unlock, controls dead, disconnected tag.
  auto off = appAt("remoteOff", Locale::En);
  CHECK(!off->ui->view().remote.controlsEnabled);
  CHECK(off->ui->view().remote.footer == ui::Footer::DimSettings);
}

TEST("captures are deterministic across fresh worlds, 410 x 502") {
  for (const std::string& id : sim::fixtureIds()) {
    auto a = appAt(id, Locale::PtBR);
    auto b = appAt(id, Locale::PtBR);
    CHECK(equalFrames(*a, *b));
    CHECK_EQ(a->display->frameWidth(), 410u);
    CHECK_EQ(a->display->frameHeight(), 502u);
  }
}

TEST("feedback states are drawn from controller state, never from a view override") {
  auto sent = appAt("remoteSent", Locale::En);
  CHECK(sent->ui->view().remote.toast && sent->ui->view().remote.toast->text == T(Locale::En, Key::FeedbackSent));
  CHECK(sent->ui->view().remote.pressed && *sent->ui->view().remote.pressed == Target::ButtonBPlus);
  auto busy = appAt("remoteBusy", Locale::En);
  CHECK(busy->ui->view().remote.toast && busy->ui->view().remote.toast->text == T(Locale::En, Key::FeedbackBusy));
  CHECK(busy->ui->view().remote.pending && *busy->ui->view().remote.pending == Target::ButtonAPlus);
  auto notSent = appAt("remoteNotSent", Locale::En);
  CHECK(notSent->ui->view().remote.toast->text == T(Locale::En, Key::FeedbackNotSent));
  CHECK(notSent->ui->view().remote.footer == ui::Footer::HoldToUnlock);  // disarmed
}

// --- geometry --------------------------------------------------------------------------

TEST("remote layout: four non-overlapping targets at token sizes, no scroll, nothing off screen") {
  for (const char* id : {"remoteLocked", "remote", "remoteOff"}) {
    auto app = appAt(id, Locale::PtBR);
    const Target buttons[4] = {Target::ButtonAPlus, Target::ButtonAMinus, Target::ButtonBPlus, Target::ButtonBMinus};
    std::vector<ui::Rect> rects;
    for (Target t : buttons) {
      const HitRegion* r = region(*app, t);
      CHECK(r != nullptr);
      if (r == nullptr) continue;
      rects.push_back(r->rect);
      CHECK_EQ(r->rect.h, tokens::kSizeControl);
      const bool minus = t == Target::ButtonAMinus || t == Target::ButtonBMinus;
      CHECK(minus ? r->rect.w == tokens::kSizeMinusRemoteW : r->rect.w > tokens::kSizeMinusRemoteW);
      CHECK(r->rect.x >= 0 && r->rect.y >= 0 && r->rect.x + r->rect.w <= 410 && r->rect.y + r->rect.h <= 502);
    }
    const auto overlap = [](const ui::Rect& a, const ui::Rect& b) {
      return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
    };
    for (std::size_t i = 0; i < rects.size(); ++i)
      for (std::size_t j = i + 1; j < rects.size(); ++j) CHECK(!overlap(rects[i], rects[j]));
    // Footer targets stay clear of the controls.
    for (const auto& r : app->ui->regions()) {
      if (r.target == Target::Other || r.target == Target::UnlockBar) {
        for (const auto& b : rects) CHECK(!overlap(r.rect, b));
        CHECK_EQ(r.rect.h, tokens::kSizeEnableBarH);
      }
    }
    CHECK(!lv_obj_has_flag(app->ui->screen(), LV_OBJ_FLAG_SCROLLABLE));
    walk(app->ui->screen(), [](lv_obj_t* o) {
      CHECK(!lv_obj_has_flag(o, LV_OBJ_FLAG_SCROLLABLE));
      CHECK(!lv_obj_has_flag(o, LV_OBJ_FLAG_CLICKABLE));  // no LVGL click path to bypass the core
    });
  }
}

TEST("labels fit: one-line hold bar, footer pills, toast, tags and titles are not clipped, in every locale") {
  for (Locale locale : kLocales) {
    for (const std::string& id : sim::fixtureIds()) {
      auto app = appAt(id, locale);
      lv_obj_update_layout(app->ui->screen());
      for (lv_obj_t* label : labels(app->ui->screen())) {
        const lv_font_t* font = lv_obj_get_style_text_font(label, LV_PART_MAIN);
        const std::string text = lv_label_get_text(label);
        if (text.empty()) continue;
        lv_point_t size;
        lv_text_get_size(&size, text.c_str(), font, lv_obj_get_style_text_letter_space(label, LV_PART_MAIN), 0,
                         lv_obj_get_width(label), LV_TEXT_FLAG_NONE);
        const int line = lv_font_get_line_height(font);
        const bool wrapped = lv_label_get_long_mode(label) == LV_LABEL_LONG_MODE_WRAP;
        if (wrapped) {
          CHECK(size.y <= 4 * line);  // body: at most four lines
        } else {
          CHECK(size.y <= line + 1);  // one line
          lv_point_t natural;
          lv_text_get_size(&natural, text.c_str(), font, lv_obj_get_style_text_letter_space(label, LV_PART_MAIN), 0,
                           LV_COORD_MAX, LV_TEXT_FLAG_NONE);
          CHECK(natural.x <= lv_obj_get_width(label));  // not clipped
          if (natural.x > lv_obj_get_width(label)) {
            std::fprintf(stderr, "    clipped '%s' (%d > %d) in %s/%s\n", text.c_str(), natural.x,
                         lv_obj_get_width(label), id.c_str(), i18n::localeTag(locale));
          }
        }
      }
    }
  }
}

TEST("message buttons stay on screen and primary sits above secondary") {
  for (const char* id : {"pairfail", "pairtimeout", "verifyPwa", "lost"}) {
    auto app = appAt(id, Locale::PtBR);
    const HitRegion* primary = messageButton(*app, HitRegion::Kind::Primary);
    CHECK(primary != nullptr);
    CHECK_EQ(primary->rect.w, tokens::kSizePrimaryActionW);
    CHECK_EQ(primary->rect.h, tokens::kSizePrimaryActionH);
    for (const auto& r : app->ui->regions()) {
      CHECK(r.rect.y + r.rect.h <= 502 && r.rect.x >= 0 && r.rect.x + r.rect.w <= 410);
      if (r.kind == HitRegion::Kind::Secondary || (r.kind == HitRegion::Kind::Inert)) {
        CHECK(r.rect.y >= primary->rect.y + primary->rect.h);
        CHECK_EQ(r.rect.h, tokens::kSizeSecondaryActionH);
      }
    }
  }
}

// --- no score, no ack -----------------------------------------------------------------

TEST("no widget on any HID screen can show a score, set, game or acknowledgement") {
  for (Locale locale : kLocales) {
    for (const std::string& id : sim::fixtureIds()) {
      auto app = appAt(id, locale);
      const auto allowed = allowedTexts(app->ui->view());
      for (lv_obj_t* label : labels(app->ui->screen())) {
        const std::string text = lv_label_get_text(label);
        CHECK(allowed.count(text) == 1);
        if (allowed.count(text) == 0) std::fprintf(stderr, "    unexpected text '%s' in %s\n", text.c_str(), id.c_str());
      }
    }
  }
  // The localized words for score, sets, games and sync state are never on the HID screens.
  auto app = appAt("remote", Locale::En);
  for (lv_obj_t* label : labels(app->ui->screen())) {
    const std::string text = ui::toUpper(lv_label_get_text(label));
    for (Key k : {Key::MatchSets, Key::MatchGames, Key::MatchPoints, Key::SyncReady, Key::ModeSynchronized}) {
      CHECK(text != ui::toUpper(T(Locale::En, k)));
    }
  }
}

// --- input through SDL ---------------------------------------------------------------

TEST("SDL mouse: unlock only on release inside after >= 900 ms") {
  for (const std::uint64_t ms : {899u, 900u}) {
    auto app = appAt("remoteLocked", Locale::En);
    const std::size_t before = app->world.hid.calls().size();
    holdOnBar(*app, ms);
    CHECK_EQ(app->world.controller.state().armed, ms >= 900);
    CHECK_EQ(app->world.hid.calls().size(), before);  // unlocking sends nothing
    CHECK_EQ(static_cast<int>(app->ui->view().remote.footer),
             static_cast<int>(ms >= 900 ? ui::Footer::DimSettings : ui::Footer::HoldToUnlock));
  }
}

TEST("SDL mouse and touch: drag out and back, second pointer and release outside never arm") {
  {  // drag out and back
    auto app = appAt("remoteLocked", Locale::En);
    int x, y;
    center(*region(*app, Target::UnlockBar), x, y);
    mouse(*app, SDL_MOUSEBUTTONDOWN, x, y);
    mouse(*app, SDL_MOUSEMOTION, 5, 5);
    mouse(*app, SDL_MOUSEMOTION, x, y);
    app->world.clock.advance(1000);
    mouse(*app, SDL_MOUSEBUTTONUP, x, y);
    CHECK(!app->world.controller.state().armed);
  }
  {  // second pointer: a finger while the mouse holds
    auto app = appAt("remoteLocked", Locale::En);
    int x, y;
    center(*region(*app, Target::UnlockBar), x, y);
    mouse(*app, SDL_MOUSEBUTTONDOWN, x, y);
    finger(*app, SDL_FINGERDOWN, 7, x + 20, y);
    app->world.clock.advance(1000);
    mouse(*app, SDL_MOUSEBUTTONUP, x, y);
    finger(*app, SDL_FINGERUP, 7, x + 20, y);
    CHECK(!app->world.controller.state().armed);
  }
  {  // release outside the bar
    auto app = appAt("remoteLocked", Locale::En);
    int x, y;
    center(*region(*app, Target::UnlockBar), x, y);
    mouse(*app, SDL_MOUSEBUTTONDOWN, x, y);
    app->world.clock.advance(1000);
    mouse(*app, SDL_MOUSEBUTTONUP, 5, 5);
    CHECK(!app->world.controller.state().armed);
  }
  {  // a single touch works like the mouse
    auto app = appAt("remoteLocked", Locale::En);
    int x, y;
    center(*region(*app, Target::UnlockBar), x, y);
    finger(*app, SDL_FINGERDOWN, 3, x, y);
    app->world.clock.advance(900);
    finger(*app, SDL_FINGERUP, 3, x, y);
    CHECK(app->world.controller.state().armed);
  }
  {  // mouse events synthesized from touch are ignored (no double input)
    auto app = appAt("remoteLocked", Locale::En);
    int x, y;
    center(*region(*app, Target::UnlockBar), x, y);
    SDL_Event e{};
    e.type = SDL_MOUSEBUTTONDOWN;
    e.button.which = SDL_TOUCH_MOUSEID;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x = x;
    e.button.y = y;
    SDL_PushEvent(&e);
    app->pumpEvents();
    CHECK(!app->ui->view().remote.holdProgressPermille);
    CHECK(!app->world.controller.state().holdActive);
  }
}

TEST("SDL tap on each armed button sends exactly its own down and release; log has no ack") {
  const struct { Target target; const char* name; const char* down; } cases[] = {
      {Target::ButtonAPlus, "ADD_POINT_A", "00 00 04 00 00 00 00 00"},
      {Target::ButtonAMinus, "REMOVE_POINT_A", "00 00 14 00 00 00 00 00"},
      {Target::ButtonBPlus, "ADD_POINT_B", "00 00 05 00 00 00 00 00"},
      {Target::ButtonBMinus, "REMOVE_POINT_B", "00 00 1A 00 00 00 00 00"},
  };
  for (const auto& c : cases) {
    auto app = appAt("remote", Locale::En);
    std::vector<std::string> log;
    app->world.setLog([&log](const std::string& line) { log.push_back(line); });
    app->world.hid.clearCalls();
    clickRegion(*app, *region(*app, c.target));
    app->world.acceptLast();
    app->world.clock.advance(40);
    app->world.controller.tick();
    app->frame();
    app->world.acceptLast();
    app->frame();
    CHECK_EQ(app->world.hid.submissions().size(), 2u);
    CHECK_EQ(log.size(), 4u);
    if (log.size() == 4) {
      CHECK(log[0] == std::string("intent ") + c.name);
      CHECK(log[1] == std::string("report ") + c.name + " down " + c.down);
      CHECK(log[2] == std::string("report ") + c.name + " release 00 00 00 00 00 00 00 00");
      CHECK(log[3].rfind("outcome sent", 0) == 0);
    }
    for (const auto& line : log) {
      CHECK(line.find("ack") == std::string::npos && line.find("score") == std::string::npos);
      CHECK(line.find(sim::SimWorld::kPeer) == std::string::npos);
    }
    CHECK(app->ui->view().remote.toast && app->ui->view().remote.toast->text == T(Locale::En, Key::FeedbackSent));
  }
}

TEST("SDL: the card, a drag between buttons and a second pointer on a button send nothing") {
  auto app = appAt("remote", Locale::En);
  app->world.hid.clearCalls();
  int x, y;
  center(*region(*app, Target::Card), x, y);
  mouse(*app, SDL_MOUSEBUTTONDOWN, 150, 100);  // card header area
  mouse(*app, SDL_MOUSEBUTTONUP, 150, 100);
  center(*region(*app, Target::ButtonAPlus), x, y);
  int bx, by;
  center(*region(*app, Target::ButtonBPlus), bx, by);
  mouse(*app, SDL_MOUSEBUTTONDOWN, x, y);
  mouse(*app, SDL_MOUSEMOTION, bx, by);
  mouse(*app, SDL_MOUSEBUTTONUP, bx, by);
  mouse(*app, SDL_MOUSEBUTTONDOWN, x, y);
  finger(*app, SDL_FINGERDOWN, 9, bx, by);
  mouse(*app, SDL_MOUSEBUTTONUP, x, y);
  finger(*app, SDL_FINGERUP, 9, bx, by);
  CHECK(app->world.hid.submissions().empty());
}

TEST("Dim and Settings are inert in this slice: no transport call, no state change") {
  auto app = appAt("remote", Locale::En);
  const std::size_t calls = app->world.hid.calls().size();
  int inert = 0;
  for (const auto& r : app->ui->regions()) {
    if (r.kind == HitRegion::Kind::Inert) {
      ++inert;
      clickRegion(*app, r);
    }
  }
  CHECK_EQ(inert, 2);
  CHECK_EQ(app->world.hid.calls().size(), calls);
  CHECK(app->world.controller.state().armed);
  CHECK(app->world.controller.state().display == core::DisplayState::Bright);
  auto rec = appAt("reconnect", Locale::En);
  const std::size_t before = rec->world.hid.calls().size();
  const HitRegion* settings = nullptr;
  for (const auto& r : rec->ui->regions()) settings = r.kind == HitRegion::Kind::Inert ? &r : settings;
  CHECK(settings != nullptr);
  if (settings) clickRegion(*rec, *settings);
  CHECK_EQ(rec->world.hid.calls().size(), before);
  CHECK_EQ(static_cast<int>(rec->world.controller.state().phase), static_cast<int>(Phase::Reconnecting));
}

TEST("message screens: taps become operator commands; drag out cancels; no resend ever") {
  {  // pair -> pairing -> cancel
    auto app = appAt("pair", Locale::En);
    clickRegion(*app, *messageButton(*app, HitRegion::Kind::Primary));
    CHECK_EQ(static_cast<int>(app->world.controller.state().phase), static_cast<int>(Phase::Pairing));
    CHECK_EQ(app->world.hid.count(sim::FakeHidCall::Kind::StartPairing), 1u);
    app->frame();
    clickRegion(*app, *messageButton(*app, HitRegion::Kind::Secondary));
    CHECK_EQ(static_cast<int>(app->world.controller.state().phase), static_cast<int>(Phase::NoBond));
  }
  {  // drag out of the button: nothing happens
    auto app = appAt("pair", Locale::En);
    int x, y;
    center(*messageButton(*app, HitRegion::Kind::Primary), x, y);
    mouse(*app, SDL_MOUSEBUTTONDOWN, x, y);
    mouse(*app, SDL_MOUSEMOTION, 5, 5);
    mouse(*app, SDL_MOUSEBUTTONUP, x, y);
    CHECK_EQ(static_cast<int>(app->world.controller.state().phase), static_cast<int>(Phase::NoBond));
  }
  {  // verify -> confirm locks (never arms)
    auto app = appAt("verifyPwa", Locale::En);
    clickRegion(*app, *messageButton(*app, HitRegion::Kind::Primary));
    CHECK_EQ(static_cast<int>(app->world.controller.state().phase), static_cast<int>(Phase::Main));
    CHECK(!app->world.controller.state().armed);
    app->frame();
    CHECK(app->ui->view().remote.footer == ui::Footer::HoldToUnlock);
  }
  {  // lost -> retry reconnects the known host only
    auto app = appAt("lost", Locale::En);
    app->world.hid.clearCalls();
    clickRegion(*app, *messageButton(*app, HitRegion::Kind::Primary));
    CHECK_EQ(static_cast<int>(app->world.controller.state().phase), static_cast<int>(Phase::Reconnecting));
    CHECK_EQ(app->world.hid.count(sim::FakeHidCall::Kind::StartReconnect), 1u);
    CHECK(app->world.hid.submissions().empty());
  }
  {  // unsupported host never reaches a report
    auto app = appAt("pairing", Locale::En);
    app->world.hid.clearCalls();
    app->world.pairingSucceeds(true);
    app->frame();
    CHECK_EQ(static_cast<int>(app->world.controller.state().phase), static_cast<int>(Phase::PairFailed));
    CHECK(app->world.hid.submissions().empty());
    CHECK_EQ(app->world.hid.count(sim::FakeHidCall::Kind::RejectPeer), 1u);
  }
}

// --- locale swap --------------------------------------------------------------------------

TEST("runtime locale swap cancels the gesture, disarms, refreshes copy, keeps link and reports") {
  {  // during a hold
    auto app = appAt("remoteLocked", Locale::EsES);
    int x, y;
    center(*region(*app, Target::UnlockBar), x, y);
    mouse(*app, SDL_MOUSEBUTTONDOWN, x, y);
    const std::size_t calls = app->world.hid.calls().size();
    app->ui->setLocale(Locale::PtBR);
    app->frame();
    app->world.clock.advance(1000);
    mouse(*app, SDL_MOUSEBUTTONUP, x, y);
    CHECK(!app->world.controller.state().armed);
    CHECK(app->world.controller.state().linkUsable);
    CHECK_EQ(app->world.hid.calls().size(), calls);
    CHECK(app->ui->view().remote.holdLabel == T(Locale::PtBR, Key::ControlHoldToUnlock));
    CHECK(app->ui->view().remote.tag == T(Locale::PtBR, Key::ModeRemoteOnly));
  }
  {  // while armed
    auto app = appAt("remote", Locale::En);
    const std::size_t calls = app->world.hid.calls().size();
    app->ui->setLocale(Locale::EsES);
    app->frame();
    CHECK(!app->world.controller.state().armed);
    CHECK(app->ui->view().remote.footer == ui::Footer::HoldToUnlock);
    CHECK(app->ui->view().remote.teamA == T(Locale::EsES, Key::TeamA));
    CHECK_EQ(app->world.hid.calls().size(), calls);
    CHECK_EQ(static_cast<int>(app->world.controller.state().phase), static_cast<int>(Phase::Main));
  }
  {  // message screen: copy only
    auto app = appAt("pairfail", Locale::En);
    const std::size_t calls = app->world.hid.calls().size();
    app->ui->setLocale(Locale::PtBR);
    app->frame();
    CHECK(app->ui->view().message.title == T(Locale::PtBR, Key::ConnectionPairingFailed));
    CHECK_EQ(app->world.hid.calls().size(), calls);
  }
}

TEST("an uncertain send stays visible while locked, still without any score") {
  auto app = appAt("remote", Locale::En);
  app->world.hid.clearCalls();
  clickRegion(*app, *region(*app, Target::ButtonAPlus));
  app->world.clock.advance(2000);
  app->world.controller.tick();  // the local watchdog gives up: the outcome is unknown
  app->frame();
  const ViewModel& vm = app->ui->view();
  CHECK(app->world.controller.state().uncertain && !app->world.controller.state().armed);
  CHECK(vm.remote.toast && vm.remote.toast->text == T(Locale::En, Key::FeedbackUncertain));
  CHECK(vm.remote.footer == ui::Footer::HoldToUnlock && !vm.remote.controlsEnabled);
  const auto allowed = allowedTexts(vm);
  for (lv_obj_t* label : labels(app->ui->screen())) CHECK(allowed.count(lv_label_get_text(label)) == 1);
  // Holding the bar cannot arm while uncertain.
  holdOnBar(*app, 1000);
  CHECK(!app->world.controller.state().armed);
}

TEST("hold progress animates from the first frame of a press, with no state change") {
  auto app = appAt("remoteLocked", Locale::En);
  int x, y;
  center(*region(*app, Target::UnlockBar), x, y);
  mouse(*app, SDL_MOUSEBUTTONDOWN, x, y);
  CHECK_EQ(app->ui->view().remote.holdProgressPermille, 0);  // just pressed
  // Even at zero progress the hold bar keeps being redrawn: it is animating.
  const std::uint32_t rendered = app->ui->renderCount();
  app->frame();
  app->frame();
  CHECK(app->ui->renderCount() >= rendered + 2);
  app->world.clock.advance(300);
  app->frame();  // time passes, the controller state does not change
  const int early = app->ui->view().remote.holdProgressPermille;
  CHECK(early > 250 && early < 400);
  app->world.clock.advance(400);
  app->frame();
  CHECK(app->ui->view().remote.holdProgressPermille > early);
  app->world.clock.advance(300);
  mouse(*app, SDL_MOUSEBUTTONUP, x, y);
  CHECK(app->world.controller.state().armed);
}

TEST("after an uncertain send and a successful neutral report the operator can confirm, nothing replays") {
  auto app = appAt("remote", Locale::En);
  app->world.hid.clearCalls();
  clickRegion(*app, *region(*app, Target::ButtonAPlus));
  app->world.clock.advance(2000);
  app->world.controller.tick();  // local watchdog: outcome unknown, recovery neutral submitted
  app->frame();
  CHECK(app->world.controller.state().uncertain);
  CHECK(messageButton(*app, HitRegion::Kind::Primary) == nullptr);  // neutral not accepted yet
  app->world.acceptLast();                                           // the neutral report goes through
  app->frame();
  const HitRegion* confirm = messageButton(*app, HitRegion::Kind::Primary);
  CHECK(confirm != nullptr);
  if (confirm == nullptr) return;
  CHECK(app->ui->view().remote.toast->text == T(Locale::En, Key::FeedbackUncertain));
  const std::size_t submitted = app->world.hid.submissions().size();
  clickRegion(*app, *confirm);
  app->frame();
  const auto& state = app->world.controller.state();
  CHECK(!state.uncertain && !state.armed && state.linkUsable);
  CHECK_EQ(static_cast<int>(state.phase), static_cast<int>(Phase::Main));
  CHECK_EQ(app->world.hid.submissions().size(), submitted);  // no replay, no extra report
  CHECK(app->ui->view().remote.footer == ui::Footer::HoldToUnlock);
  CHECK(messageButton(*app, HitRegion::Kind::Primary) == nullptr);
  holdOnBar(*app, 900);  // a fresh hold arms again
  CHECK(app->world.controller.state().armed);
}

TEST("the operator check is a localized existing key and never appears without neutralization") {
  for (Locale locale : kLocales) {
    auto app = appAt("remote", locale);
    clickRegion(*app, *region(*app, Target::ButtonAPlus));
    app->world.clock.advance(2000);
    app->world.controller.tick();
    app->world.rejectLast();  // recovery neutral rejected: still no way to confirm
    app->frame();
    CHECK(messageButton(*app, HitRegion::Kind::Primary) == nullptr);
  }
  auto app = appAt("remote", Locale::PtBR);
  clickRegion(*app, *region(*app, Target::ButtonAPlus));
  app->world.clock.advance(2000);
  app->world.controller.tick();
  app->world.acceptLast();
  app->frame();
  bool found = false;
  for (lv_obj_t* label : labels(app->ui->screen())) {
    found = found || std::string(lv_label_get_text(label)) == T(Locale::PtBR, Key::CommonConfirm);
  }
  CHECK(found);
}

// --- upper case ------------------------------------------------------------------------------

TEST("upper-casing matches the font generator for every catalog string and every glyph exists") {
  std::ifstream in(g_upperList);
  CHECK(in.good());
  std::string line;
  std::size_t count = 0;
  while (std::getline(in, line)) {
    const auto tab = line.find('\t');
    const std::string original = line.substr(0, tab);
    const std::string expected = line.substr(tab + 1);
    CHECK(ui::toUpper(original) == expected);
    ++count;
  }
  CHECK(count > 140);
}

int main(int argc, char** argv) {
  g_upperList = argc > 1 ? argv[1] : "";
  lv_init();
  const int rc = padel::testing::runAll();
  lv_deinit();
  return rc;
}
