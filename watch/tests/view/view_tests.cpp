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

std::vector<std::string> allFixtures() { return sim::fixtureIds(); }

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
  add(vm.list.title);
  add(vm.list.summaryLabel);
  add(vm.list.summaryValue);
  for (const auto& row : vm.list.rows) {
    add(row.label);
    add(row.value);
  }
  for (const auto& option : vm.list.options) {
    add(option.label);
    add(option.sublabel);
  }
  if (vm.list.toast) add(vm.list.toast->text);
  add(vm.wakeHint);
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
  for (const std::string& id : allFixtures()) {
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
    for (const std::string& id : allFixtures()) {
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
    for (const std::string& id : allFixtures()) {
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

const HitRegion* byCommand(const sim::SimApp& app, ui::Command command, int arg = -1) {
  for (const auto& r : app.ui->regions()) {
    if (r.kind == HitRegion::Kind::Tap && r.command == command && (arg < 0 || r.arg == arg)) return &r;
  }
  return nullptr;
}

const HitRegion* regionOfKind(const sim::SimApp& app, HitRegion::Kind kind, int nth = 0) {
  for (const auto& r : app.ui->regions()) {
    if (r.kind == kind && nth-- == 0) return &r;
  }
  return nullptr;
}

using core::Route;

TEST("Dim dims keeping the arm; Settings opens disarmed; both are real taps through the controller") {
  {
    auto app = appAt("remote", Locale::En);
    const std::size_t calls = app->world.hid.calls().size();
    clickRegion(*app, *region(*app, Target::DimButton));
    CHECK(app->world.controller.state().display == core::DisplayState::Dimmed);
    CHECK(app->world.controller.state().armed);
    CHECK(app->ui->view().dimmed);
    CHECK_EQ(app->world.hid.calls().size(), calls);
  }
  {  // armed footer
    auto app = appAt("remote", Locale::En);
    clickRegion(*app, *region(*app, Target::SettingsButton));
    CHECK(app->world.controller.state().route == Route::Settings);
    CHECK(!app->world.controller.state().armed);
    CHECK(app->ui->view().kind == ViewModel::Kind::List);
    CHECK(!app->ui->view().status.visible);
  }
  {  // disarmed compact icon
    auto app = appAt("remoteLocked", Locale::En);
    clickRegion(*app, *region(*app, Target::SettingsButton));
    CHECK(app->world.controller.state().route == Route::Settings);
  }
}

TEST("Settings opens from Reconnecting and LinkLost; link events keep processing while it is open") {
  for (const char* id : {"reconnect", "lost"}) {
    auto app = appAt(id, Locale::En);
    const HitRegion* settings = regionOfKind(*app, HitRegion::Kind::Secondary);
    CHECK(settings != nullptr);
    if (!settings) continue;
    CHECK(settings->command == ui::Command::OpenSettings);
    const std::size_t calls = app->world.hid.calls().size();
    clickRegion(*app, *settings);
    CHECK(app->world.controller.state().route == Route::Settings);
    CHECK_EQ(app->world.hid.calls().size(), calls);  // no transport call from opening it
  }
  auto app = appAt("reconnect", Locale::En);
  clickRegion(*app, *regionOfKind(*app, HitRegion::Kind::Secondary));
  app->world.linkUp();
  app->world.acceptLast();  // the link comes up behind the open list
  CHECK(app->world.controller.state().route == Route::Settings);
  CHECK(app->world.controller.state().phase == Phase::VerifyPwa);
  clickRegion(*app, *byCommand(*app, ui::Command::Back));
  CHECK(app->ui->view().kind == ViewModel::Kind::Message);
}

TEST("operator-check footer has a working Settings icon") {
  auto app = appAt("remote", Locale::En);
  clickRegion(*app, *region(*app, Target::ButtonAPlus));  // down submitted
  app->world.acceptLast();
  app->world.clock.advance(40);
  app->world.controller.tick();  // release submitted
  app->world.rejectLast();       // outcome unknown: uncertain, a recovery neutral goes out
  app->world.acceptLast();       // neutral accepted: the operator may check
  app->frame();
  const HitRegion* settings = byCommand(*app, ui::Command::OpenSettings);
  CHECK(settings != nullptr);
  if (settings) {
    clickRegion(*app, *settings);
    CHECK(app->world.controller.state().route == Route::Settings);
  }
}

TEST("Back and Lock return to the phase screen, disarmed; pages go back one level") {
  auto app = appAt("settingsRemote", Locale::En);
  CHECK(app->ui->view().kind == ViewModel::Kind::List);
  clickRegion(*app, *byCommand(*app, ui::Command::OpenPage, static_cast<int>(Route::Brightness)));
  CHECK(app->world.controller.state().route == Route::Brightness);
  clickRegion(*app, *byCommand(*app, ui::Command::Back));
  CHECK(app->world.controller.state().route == Route::Settings);
  clickRegion(*app, *byCommand(*app, ui::Command::Back));
  CHECK(app->world.controller.state().route == Route::None);
  CHECK(!app->world.controller.state().armed);
  CHECK(app->ui->view().kind == ViewModel::Kind::Remote);
  CHECK(app->ui->view().remote.footer == ui::Footer::HoldToUnlock);

  auto lock = appAt("settings", Locale::En);
  clickRegion(*lock, *byCommand(*lock, ui::Command::Lock));
  CHECK(lock->world.controller.state().route == Route::None);
  CHECK(!lock->world.controller.state().armed);
}

TEST("settings list: exact rows, Connection inert, Control mode opens its page, Vibration disabled, no status bar") {
  for (Locale locale : kLocales) {
    auto app = appAt("settings", locale);
    const auto& list = app->ui->view().list;
    CHECK(!app->ui->view().status.visible);
    CHECK(list.title == T(locale, Key::SettingsTitle));
    CHECK_EQ(list.rows.size(), 10u);  // no Set history row in HID
    CHECK(list.rows[0].label == T(locale, Key::SettingsConnection));
    CHECK(list.rows[0].value == T(locale, Key::ConnectionBluetooth));
    CHECK(list.rows[1].label == T(locale, Key::SettingsMode));
    CHECK(list.rows[1].value == T(locale, Key::SettingsModeRemoteOnly));
    CHECK(list.rows[2].value == T(locale, locale == Locale::En ? Key::LocaleEn : locale == Locale::PtBR ? Key::LocalePtBR : Key::LocaleEsES));
    CHECK(list.rows[3].value == "60%" && list.rows[4].value == "15%");
    CHECK(list.rows[5].value.find("1") == 0 && list.rows[6].value.find("5") == 0);
    CHECK(list.rows[7].label == T(locale, Key::SettingsHaptics) && !list.rows[7].enabled);
    CHECK(list.rows[7].value == T(locale, Key::CommonUnavailable));
    CHECK(list.rows[8].label == T(locale, Key::ControlLock));
    CHECK(list.rows[9].label == T(locale, Key::SettingsAbout) && list.rows[9].value == "v0.1.0");
    // Inert: Connection and Vibration produce no command and no state change; Control mode opens.
    CHECK(list.rows[1].command == ui::Command::OpenPage && list.rows[1].arg == static_cast<int>(Route::Mode));
    int inert = 0;
    for (const auto& r : app->ui->regions()) inert += r.kind == HitRegion::Kind::Inert ? 1 : 0;
    CHECK_EQ(inert, 2);
    const std::size_t calls = app->world.hid.calls().size();
    for (const auto& r : app->ui->regions()) {
      if (r.kind == HitRegion::Kind::Inert) clickRegion(*app, r);
    }
    CHECK_EQ(app->world.hid.calls().size(), calls);
    CHECK(app->world.controller.state().route == Route::Settings);
    CHECK_EQ(app->world.settings.writes, 0);
  }
}

TEST("Control mode page: HID-only options, the active connection, nothing selectable but Remote only") {
  for (Locale locale : kLocales) {
    auto app = appAt("modeHidOnly", locale);
    const auto& view = app->ui->view();
    CHECK(app->world.controller.state().route == Route::Mode);
    CHECK(view.list.layout == ui::ListView::Layout::Modes);
    CHECK(!view.status.visible);
    CHECK(view.list.title == T(locale, Key::SettingsMode));
    CHECK(view.list.summaryLabel == T(locale, Key::SettingsModeEffective));
    CHECK(view.list.summaryValue == T(locale, Key::SettingsModeRemoteOnly));
    CHECK_EQ(view.list.options.size(), 3u);
    const Key labels[3] = {Key::SettingsModeAutomatic, Key::SettingsModeSynchronized, Key::SettingsModeRemoteOnly};
    for (std::size_t i = 0; i < 3; ++i) {
      CHECK(view.list.options[i].label == T(locale, labels[i]));
      CHECK_EQ(view.list.options[i].enabled, i == 2);
      CHECK_EQ(view.list.options[i].selected, i == 2);
    }
    CHECK(view.list.options[0].sublabel == T(locale, Key::SettingsModeUnavailable));
    CHECK(view.list.options[1].sublabel == T(locale, Key::SettingsModeUnavailable));
    CHECK(view.list.options[2].sublabel == T(locale, Key::SettingsModeHidHint));
    // Exactly one way to pick and one way back; everything else is inert.
    int picks = 0, inert = 0;
    for (const auto& r : app->ui->regions()) {
      picks += r.command == ui::Command::Pick ? 1 : 0;
      inert += r.kind == HitRegion::Kind::Inert ? 1 : 0;
    }
    CHECK_EQ(picks, 1);
    CHECK_EQ(inert, 3);  // the card and the two disabled rows
    CHECK(byCommand(*app, ui::Command::Back) != nullptr);
    CHECK(byCommand(*app, ui::Command::Pick, 2) != nullptr);
  }
}

TEST("Control mode page: disabled options, the current mode and Back change nothing") {
  for (Locale locale : kLocales) {
    auto app = appAt("modeHidOnly", locale);
    auto& c = app->world.controller;
    const auto before = c.state().settings;
    const int writes = app->world.settings.writes;
    const int attempts = app->world.settings.saveAttempts;
    const std::size_t calls = app->world.hid.calls().size();
    for (const auto& r : app->ui->regions()) {
      if (r.kind == HitRegion::Kind::Inert) clickRegion(*app, r);
    }
    CHECK(c.state().route == Route::Mode);
    clickRegion(*app, *byCommand(*app, ui::Command::Pick, 2));  // Remote only is already current
    CHECK(c.state().route == Route::Mode);
    CHECK(c.state().settings == before);  // locale, brightness, timeouts and mode unchanged
    CHECK(c.state().settings.preferredMode == core::kModeHid);
    CHECK_EQ(app->world.settings.writes, writes);
    CHECK_EQ(app->world.settings.saveAttempts, attempts);
    CHECK_EQ(app->world.hid.calls().size(), calls);  // no link command, no report
    CHECK(!c.state().armed);
    clickRegion(*app, *byCommand(*app, ui::Command::Back));
    CHECK(c.state().route == Route::Settings);
    CHECK(app->ui->view().list.rows[1].value == T(locale, Key::SettingsModeRemoteOnly));
  }
}

TEST("Control mode page opens from the Settings row and shows no score or history") {
  auto app = appAt("settings", Locale::En);
  clickRegion(*app, *byCommand(*app, ui::Command::OpenPage, static_cast<int>(Route::Mode)));
  CHECK(app->world.controller.state().route == Route::Mode);
  for (lv_obj_t* label : labels(app->ui->screen())) {
    const std::string text = ui::toUpper(lv_label_get_text(label));
    // sync.ready reads "Synchronized", the same word as the disabled mode name, so it is not listed.
    for (Key k : {Key::MatchSets, Key::MatchGames, Key::MatchPoints, Key::MatchSetHistory, Key::MatchNoHistory,
                  Key::ModeSynchronized}) {
      CHECK(text != ui::toUpper(T(Locale::En, k)));
    }
  }
}

TEST("settings rows fit one screen without scrolling and stay inside it") {
  for (Locale locale : kLocales) {
    auto app = appAt("settings", locale);
    for (const auto& r : app->ui->regions()) {
      CHECK(r.rect.y >= 0 && r.rect.y + r.rect.h <= 502 && r.rect.x >= 0 && r.rect.x + r.rect.w <= 410);
    }
  }
}

TEST("option pages: selected = current, rule-disabled rows visible and inert, picks save") {
  auto app = appAt("brightness", Locale::En);
  auto& list = app->ui->view().list;
  CHECK_EQ(list.options.size(), 5u);
  CHECK(list.options[2].selected && list.options[2].label == "60%");
  CHECK(list.options[0].enabled && list.options[4].enabled);
  clickRegion(*app, *byCommand(*app, ui::Command::Pick, 3));
  CHECK_EQ(app->world.controller.state().settings.brightnessPercent, 80);
  CHECK(app->world.controller.state().route == Route::Brightness);  // the list stays open
  CHECK(app->ui->view().list.options[3].selected);
  CHECK(app->world.settings.record && app->world.settings.record->brightnessPercent == 80);

  auto dim = appAt("dimBrightness", Locale::En);
  const auto writes = dim->world.settings.writes;
  clickRegion(*dim, *byCommand(*dim, ui::Command::Pick, 4));  // 40 is below 60: allowed
  CHECK_EQ(dim->world.controller.state().settings.dimBrightnessPercent, 40);
  CHECK_EQ(dim->world.settings.writes, writes + 1);

  auto sleep = appAt("sleepTimeout", Locale::En);
  const auto& opts = sleep->ui->view().list.options;
  CHECK_EQ(opts.size(), 5u);
  CHECK(!opts[4].enabled && opts[4].label == T(Locale::En, Key::SettingsNever));
  CHECK(opts[4].sublabel == T(Locale::En, Key::CommonUnavailable));
  bool inertNever = false;
  for (const auto& r : sleep->ui->regions()) inertNever |= r.kind == HitRegion::Kind::Inert;
  CHECK(inertNever);
  const auto w = sleep->world.settings.writes;
  for (const auto& r : sleep->ui->regions()) {
    if (r.kind == HitRegion::Kind::Inert) clickRegion(*sleep, r);
  }
  CHECK_EQ(sleep->world.settings.writes, w);
  CHECK_EQ(sleep->world.settings.saveAttempts, w);
  CHECK_EQ(sleep->world.controller.state().settings.sleepAfterSec, 300);
}

TEST("a row held while the display dims or sleeps never completes a pick") {
  for (const std::uint64_t idleMs : {60000ull, 300000ull}) {
    auto app = appAt("brightness", Locale::En);
    int x, y;
    center(*byCommand(*app, ui::Command::Pick, 3), x, y);
    mouse(*app, SDL_MOUSEBUTTONDOWN, x, y);
    app->world.clock.advance(idleMs);  // the release itself runs the dim or sleep deadline
    mouse(*app, SDL_MOUSEBUTTONUP, x, y);
    CHECK(app->world.controller.state().display != core::DisplayState::Bright);
    CHECK_EQ(app->world.controller.state().settings.brightnessPercent, 60);
    CHECK_EQ(app->world.settings.saveAttempts, 0);
    // The next separate touch only wakes, whatever it lands on.
    mouse(*app, SDL_MOUSEBUTTONDOWN, x, y);
    mouse(*app, SDL_MOUSEBUTTONUP, x, y);
    CHECK(app->world.controller.state().display == core::DisplayState::Bright);
    CHECK_EQ(app->world.controller.state().settings.brightnessPercent, 60);
    if (idleMs == 60000ull) {  // dim keeps the list; sleep cleared the route, so only dim can pick again
      clickRegion(*app, *byCommand(*app, ui::Command::Pick, 3));
      CHECK_EQ(app->world.controller.state().settings.brightnessPercent, 80);
    } else {
      CHECK(app->world.controller.state().route == Route::None);
    }
  }
}

TEST("a held row dimmed and woken by a second finger leaves no stale tap") {
  auto app = appAt("brightness", Locale::En);
  int x, y;
  center(*byCommand(*app, ui::Command::Pick, 3), x, y);
  mouse(*app, SDL_MOUSEBUTTONDOWN, x, y);
  app->world.clock.advance(60000);
  finger(*app, SDL_FINGERDOWN, 5, x, y);  // wakes; the held mouse tap must not survive
  CHECK(app->world.controller.state().display == core::DisplayState::Bright);
  finger(*app, SDL_FINGERUP, 5, x, y);
  mouse(*app, SDL_MOUSEBUTTONUP, x, y);
  CHECK_EQ(app->world.controller.state().settings.brightnessPercent, 60);
  CHECK_EQ(app->world.settings.saveAttempts, 0);
  // The next plain tap is a fresh first pointer and picks.
  clickRegion(*app, *byCommand(*app, ui::Command::Pick, 3));
  CHECK_EQ(app->world.controller.state().settings.brightnessPercent, 80);
}

TEST("a rule-disabled option is visible and inert") {
  auto app = appAt("dimTimeout", Locale::En);
  app->world.controller.setSleepTimeout(120);  // 15 s, 30 s, 60 s stay below; 120 s is now not below sleep
  app->frame();
  const auto& opts = app->ui->view().list.options;
  CHECK(!opts[3].enabled);
  CHECK(opts[3].label == "2 min");
  const auto writes = app->world.settings.writes;
  for (const auto& r : app->ui->regions()) {
    if (r.kind == HitRegion::Kind::Inert) clickRegion(*app, r);
  }
  CHECK_EQ(app->world.settings.writes, writes);
  CHECK_EQ(app->world.settings.saveAttempts, writes);
  CHECK_EQ(app->world.controller.state().settings.dimAfterSec, 60);
}

TEST("language pick refreshes every visible string with no transport call") {
  auto app = appAt("language", Locale::EsES);
  const std::size_t calls = app->world.hid.calls().size();
  CHECK(app->ui->view().list.title == T(Locale::EsES, Key::SettingsLanguage));
  CHECK(app->ui->view().list.options[0].selected);
  clickRegion(*app, *byCommand(*app, ui::Command::Pick, 2));  // Portuguese
  app->frame();
  CHECK(app->ui->view().list.title == T(Locale::PtBR, Key::SettingsLanguage));
  CHECK(app->ui->view().list.options[2].selected);
  CHECK(app->world.settings.record && app->world.settings.record->locale == "pt-BR");
  CHECK_EQ(app->world.hid.calls().size(), calls);
  clickRegion(*app, *byCommand(*app, ui::Command::Back));
  CHECK(app->ui->view().list.rows[2].label == T(Locale::PtBR, Key::SettingsLanguage));
}

TEST("a failed save shows the message at the list bottom and keeps the value") {
  for (Locale locale : kLocales) {
    auto app = appAt("settingsSaveErr", locale);
    const auto& list = app->ui->view().list;
    CHECK(list.toast && list.toast->text == T(locale, Key::SettingsSaveFailed));
    CHECK(list.options[3].selected);
    CHECK_EQ(app->world.controller.state().settings.brightnessPercent, 80);
    CHECK(!app->world.settings.record || app->world.settings.record->brightnessPercent != 80);
  }
}

TEST("About shows the build version and the advertised name, nothing secret") {
  for (Locale locale : kLocales) {
    auto app = appAt("about", locale);
    const auto& list = app->ui->view().list;
    CHECK(list.title == T(locale, Key::SettingsAbout));
    CHECK_EQ(list.rows.size(), 2u);
    CHECK(list.rows[0].label == T(locale, Key::SettingsFirmwareVersion) && list.rows[0].value == "v0.1.0");
    CHECK(list.rows[1].label == T(locale, Key::ConnectionBluetooth) && list.rows[1].value == "Padel Remote-3F2A");
  }
}

// --- power and battery frames ---------------------------------------------------------------

TEST("asleep is an all-black frame with no widget; dimmed scales the screen but not the hint") {
  for (Locale locale : kLocales) {
    auto asleep = appAt("asleep", locale);
    CHECK(asleep->ui->view().kind == ViewModel::Kind::Off);
    CHECK_EQ(litPixels(*asleep), 0u);
    CHECK(labels(asleep->ui->screen()).empty());
    CHECK(asleep->ui->regions().empty());

    auto dimmed = appAt("dimmed", locale);
    auto bright = appAt("remote", locale);
    CHECK(dimmed->ui->view().dimmed && dimmed->ui->view().wakeHint == T(locale, Key::ControlWakeHint));
    // A team A plus-button pixel is scaled to (255 - 184) / 255 of the bright one.
    const auto px = [](const sim::SimApp& a, int x, int y) {
      return a.display->frame() + y * a.display->frameStride() + x * 4;
    };
    const std::uint8_t* b = px(*bright, 300, 160);
    const std::uint8_t* d = px(*dimmed, 300, 160);
    for (int c = 0; c < 3; ++c) CHECK(d[c] * 255 <= b[c] * 75 + 255);
    CHECK(d[0] > 0 || d[1] > 0 || d[2] > 0);
    // The hint pill keeps its surface colour (unscaled it is ~34, scaled by the scrim ~9).
    const std::uint8_t* pill = px(*dimmed, 205 - 60, tokens::kSizeWakeHintY + 2);
    CHECK(std::max({pill[0], pill[1], pill[2]}) >= 0x20);
  }
}

TEST("dimmed and remoteDimmed share the same frame; neither has a command target") {
  auto a = appAt("dimmed", Locale::En);
  auto b = appAt("remoteDimmed", Locale::En);
  CHECK(equalFrames(*a, *b));
  CHECK(a->world.controller.state().armed);  // the 60 s dim keeps the arm
  // The overlay itself is not a region: it adds no tap target.
  const auto remoteRegions = appAt("remote", Locale::En)->ui->regions().size();
  CHECK_EQ(a->ui->regions().size(), remoteRegions);
}

TEST("battery: unavailable is a dash and an empty outline; low is coral and toasts once") {
  for (Locale locale : kLocales) {
    auto none = appAt("nobattery", locale);
    CHECK(!none->ui->view().status.batteryAvailable);
    CHECK(none->ui->view().status.battery == "—");
    auto low = appAt("lowbat", locale);
    CHECK(low->ui->view().status.batteryLow);
    CHECK(low->ui->view().status.battery == "8%");
    CHECK(low->ui->view().remote.toast && low->ui->view().remote.toast->text == T(locale, Key::BatteryLow));
    auto normal = appAt("remote", locale);
    CHECK(!normal->ui->view().status.batteryLow && normal->ui->view().status.batteryAvailable);
    CHECK(normal->ui->view().status.battery == "82%");
  }
}

TEST("a toast is gone at the next tick, the low-battery state stays") {
  auto app = appAt("lowbat", Locale::En);
  app->world.clock.thaw();
  app->world.clock.skip(2000);
  app->world.controller.tick();
  app->frame();
  CHECK(!app->ui->view().remote.toast);
  CHECK(app->ui->view().status.batteryLow);
}

// --- wake touch through SDL --------------------------------------------------------------------

TEST("SDL: a wake touch over A+ emits nothing; a separate tap then scores") {
  auto app = appAt("dimmed", Locale::En);
  const HitRegion& plus = *region(*app, Target::ButtonAPlus);
  app->world.hid.clearCalls();
  clickRegion(*app, plus);
  CHECK(app->world.controller.state().display == core::DisplayState::Bright);
  CHECK(app->world.controller.state().armed);
  CHECK(app->world.hid.submissions().empty());
  clickRegion(*app, *region(*app, Target::ButtonAPlus));
  CHECK_EQ(app->world.hid.submissions().size(), 1u);
}

TEST("SDL: after sleep the wake touch never arms, a separate 900 ms hold does") {
  auto app = appAt("asleep", Locale::En);
  CHECK(app->ui->regions().empty());
  app->world.clock.advance(1);
  // The Off frame has no regions, so the wake touch lands on nothing and is eaten.
  mouse(*app, SDL_MOUSEBUTTONDOWN, 200, 470);
  app->world.clock.advance(1200);
  mouse(*app, SDL_MOUSEBUTTONUP, 200, 470);
  app->frame();
  CHECK(app->world.controller.state().display == core::DisplayState::Bright);
  CHECK(!app->world.controller.state().armed);
  holdOnBar(*app, 899);
  CHECK(!app->world.controller.state().armed);
  holdOnBar(*app, 900);
  CHECK(app->world.controller.state().armed);
}

TEST("SDL: a wake touch on a list row does nothing; a second finger on a row does nothing; drag out cancels") {
  {
    auto app = appAt("brightness", Locale::En);
    app->world.controller.onDisplay(application::DisplayEvent::Dim);
    app->frame();
    clickRegion(*app, *byCommand(*app, ui::Command::Pick, 3));  // the wake touch
    CHECK_EQ(app->world.controller.state().settings.brightnessPercent, 60);
    CHECK(app->world.controller.state().display == core::DisplayState::Bright);
    clickRegion(*app, *byCommand(*app, ui::Command::Pick, 3));  // a separate tap picks
    CHECK_EQ(app->world.controller.state().settings.brightnessPercent, 80);
  }
  {
    auto app = appAt("brightness", Locale::En);
    int x, y, x2, y2;
    center(*byCommand(*app, ui::Command::Pick, 3), x, y);
    center(*byCommand(*app, ui::Command::Pick, 4), x2, y2);
    finger(*app, SDL_FINGERDOWN, 1, x, y);
    finger(*app, SDL_FINGERDOWN, 2, x2, y2);
    finger(*app, SDL_FINGERUP, 2, x2, y2);
    finger(*app, SDL_FINGERUP, 1, x, y);
    CHECK_EQ(app->world.controller.state().settings.brightnessPercent, 60);
  }
  {
    auto app = appAt("brightness", Locale::En);
    int x, y, x2, y2;
    center(*byCommand(*app, ui::Command::Pick, 3), x, y);
    center(*byCommand(*app, ui::Command::Pick, 4), x2, y2);
    mouse(*app, SDL_MOUSEBUTTONDOWN, x, y);
    mouse(*app, SDL_MOUSEMOTION, x2, y2);
    mouse(*app, SDL_MOUSEMOTION, x, y);
    mouse(*app, SDL_MOUSEBUTTONUP, x, y);
    CHECK_EQ(app->world.controller.state().settings.brightnessPercent, 60);
  }
}

TEST("SDL: a language pick mid-attempt keeps the neutral release and sends nothing extra") {
  auto app = appAt("remote", Locale::En);
  app->world.hid.clearCalls();
  clickRegion(*app, *region(*app, Target::ButtonAPlus));
  CHECK_EQ(app->world.hid.submissions().size(), 1u);
  app->ui->setLocale(Locale::PtBR);
  app->world.acceptLast();
  app->world.clock.advance(40);
  app->world.controller.tick();
  app->world.acceptLast();
  CHECK_EQ(app->world.hid.submissions().size(), 2u);  // one down, one neutral release
  CHECK(app->world.hid.submissions().back().report == hid_v2::kNeutralReleaseReport);
}

TEST("every glyph of every drawn label exists in its font, including the version, dash and device name") {
  for (Locale locale : kLocales) {
    for (const std::string& id : allFixtures()) {
      auto app = appAt(id, locale);
      for (lv_obj_t* label : labels(app->ui->screen())) {
        const lv_font_t* font = lv_obj_get_style_text_font(label, LV_PART_MAIN);
        const std::string text = lv_label_get_text(label);
        for (std::size_t i = 0; i < text.size();) {
          const auto lead = static_cast<std::uint8_t>(text[i]);
          const int len = lead < 0x80 ? 1 : lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : 4;
          std::uint32_t cp = len == 1 ? lead : lead & (0xFF >> (len + 1));
          for (int k = 1; k < len && i + k < text.size(); ++k) cp = (cp << 6) | (text[i + k] & 0x3F);
          i += len;
          if (cp == '\n') continue;
          lv_font_glyph_dsc_t dsc;
          const bool ok = lv_font_get_glyph_dsc(font, &dsc, cp, 0);
          CHECK(ok);
          if (!ok) std::fprintf(stderr, "    missing glyph U+%04X in '%s' (%s/%s)\n", cp, text.c_str(), id.c_str(), i18n::localeTag(locale));
        }
      }
    }
  }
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
