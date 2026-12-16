// Padel Watch Remote desktop simulator (410 x 502 SDL2 window, LVGL software renderer).
//
//   padel-watch-sim [--locale es-ES|en|pt-BR] [--fixture <id>] [--capture <png>]
//                   [--init-fail <code>] [--smoke] [--list-fixtures]
//
// --fixture <id>   start in that screen state (frozen fake time), still interactive
// --capture <png>  with --fixture: render one frame, write the PNG and exit
// --smoke          render one frame, verify window/buffer size, print a summary and exit
// SDL_VIDEODRIVER=dummy runs the same path without a display.
// Mouse and touch drive the same gesture path as the product; mock link controls are keys
// (see --help). Intent, report stage and local outcome are logged to stdout.

#include <SDL.h>

#include <cstdio>
#include <cstring>
#include <string>

#include "scenario_runner.h"
#include "sim_app.h"

namespace {

int usage() {
  std::fprintf(stderr,
               "usage: padel-watch-sim [--locale es-ES|en|pt-BR] [--fixture <id>] [--capture <png>]\n"
               "                       [--init-fail <code>] [--smoke] [--list-fixtures] [--help]\n");
  return 2;
}

std::uint32_t tickMs() { return SDL_GetTicks(); }

}  // namespace

int main(int argc, char** argv) {
  using namespace padel;
  i18n::Locale locale = i18n::Locale::EsES;
  bool smoke = false;
  std::string fixture;
  std::string capturePath;
  std::string initFail;
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    const bool hasValue = i + 1 < argc;
    if (arg == "--smoke") {
      smoke = true;
    } else if (arg == "--list-fixtures") {
      for (const auto& id : sim::fixtureIds()) std::printf("%s\n", id.c_str());
      return 0;
    } else if (arg == "--help") {
      usage();
      std::printf("%s", sim::SimApp::helpText());
      return 0;
    } else if (arg == "--locale" && hasValue) {
      const char* tag = argv[++i];
      locale = i18n::parseLocale(tag);
      if (std::strcmp(i18n::localeTag(locale), tag) != 0) {
        std::fprintf(stderr, "unsupported locale: %s\n", tag);
        return usage();
      }
    } else if (arg == "--fixture" && hasValue) {
      fixture = argv[++i];
    } else if (arg == "--capture" && hasValue) {
      capturePath = argv[++i];
    } else if (arg == "--init-fail" && hasValue) {
      initFail = argv[++i];
    } else {
      return usage();
    }
  }
  if (!capturePath.empty() && fixture.empty()) {
    std::fprintf(stderr, "--capture needs --fixture\n");
    return usage();
  }

  lv_init();
  lv_tick_set_cb(tickMs);
  std::string error;
  auto app = sim::SimApp::create(locale, error);
  if (!app) {
    std::fprintf(stderr, "simulator: %s\n", error.c_str());
    return 1;
  }
  app->world.setLog([](const std::string& line) { std::printf("%s\n", line.c_str()); });

  int status = 0;
  if (!fixture.empty()) {
    if (!sim::playFixture(app->world, fixture)) {
      std::fprintf(stderr, "unknown fixture: %s (see --list-fixtures)\n", fixture.c_str());
      status = 2;
    } else {
      app->frame();
      if (!capturePath.empty()) {
        if (!app->capture(capturePath)) {
          std::fprintf(stderr, "cannot write %s\n", capturePath.c_str());
          status = 1;
        }
      } else if (!smoke) {
        app->world.clock.thaw();
      }
    }
  } else {
    app->startBoot(initFail.empty() ? std::nullopt : std::optional<std::string>(initFail));
    app->frame();
  }

  if (smoke && status == 0) {
    int windowW = 0;
    int windowH = 0;
    SDL_GetWindowSize(app->display->window(), &windowW, &windowH);
    std::printf("simulator: window=%dx%d buffer=%ux%u locale=%s driver=%s\n", windowW, windowH,
                app->display->frameWidth(), app->display->frameHeight(), i18n::localeTag(locale),
                SDL_GetCurrentVideoDriver());
    const bool ok = windowW == sim::kScreenWidth && windowH == sim::kScreenHeight &&
                    app->display->frameWidth() == sim::kScreenWidth &&
                    app->display->frameHeight() == sim::kScreenHeight;
    status = ok ? 0 : 1;
  } else if (status == 0 && capturePath.empty()) {
    std::printf("%s", sim::SimApp::helpText());
    while (app->pumpEvents()) {
      app->frame();
      SDL_Delay(8);
    }
  }
  app.reset();
  lv_deinit();
  return status;
}
