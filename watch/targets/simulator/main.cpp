// Padel Watch Remote desktop simulator (410 x 502 SDL2 window, LVGL software renderer).
//
//   padel-watch-sim [--locale es-ES|en|pt-BR] [--smoke]
//
// --smoke renders one frame, verifies window/buffer size, prints a summary and exits.
// SDL_VIDEODRIVER=dummy runs the same path without a display.

#include <SDL.h>

#include <cstdio>
#include <cstring>
#include <string>

#include "lvgl.h"
#include "placeholder_screen.h"
#include "sdl_display.h"
#include "ui/i18n/format.h"

namespace {

int usage() {
  std::fprintf(stderr, "usage: padel-watch-sim [--locale es-ES|en|pt-BR] [--smoke]\n");
  return 2;
}

std::uint32_t tickMs() { return SDL_GetTicks(); }

}  // namespace

int main(int argc, char** argv) {
  using namespace padel;
  i18n::Locale locale = i18n::Locale::EsES;
  bool smoke = false;
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--smoke") == 0) {
      smoke = true;
    } else if (std::strcmp(argv[i], "--locale") == 0 && i + 1 < argc) {
      const char* tag = argv[++i];
      locale = i18n::parseLocale(tag);
      if (std::strcmp(i18n::localeTag(locale), tag) != 0) {
        std::fprintf(stderr, "unsupported locale: %s\n", tag);
        return usage();
      }
    } else {
      return usage();
    }
  }

  lv_init();
  lv_tick_set_cb(tickMs);
  std::string error;
  auto display = sim::SdlDisplay::create(error);
  if (!display) {
    std::fprintf(stderr, "simulator: %s\n", error.c_str());
    return 1;
  }
  sim::showPlaceholderScreen(display->display(), locale);

  if (smoke) {
    lv_refr_now(display->display());
    int windowW = 0;
    int windowH = 0;
    SDL_GetWindowSize(display->window(), &windowW, &windowH);
    std::printf("simulator: window=%dx%d buffer=%ux%u locale=%s driver=%s\n", windowW, windowH,
                display->frameWidth(), display->frameHeight(), i18n::localeTag(locale),
                SDL_GetCurrentVideoDriver());
    const bool ok = windowW == sim::kScreenWidth && windowH == sim::kScreenHeight &&
                    display->frameWidth() == sim::kScreenWidth &&
                    display->frameHeight() == sim::kScreenHeight;
    display.reset();
    lv_deinit();
    return ok ? 0 : 1;
  }

  bool running = true;
  while (running) {
    SDL_Event event;
    while (SDL_PollEvent(&event) != 0) {
      if (event.type == SDL_QUIT) {
        running = false;
      }
    }
    lv_timer_handler();
    SDL_Delay(5);
  }
  display.reset();
  lv_deinit();
  return 0;
}
