#include "sim_app.h"

#include <cstdio>

#include "png_writer.h"

namespace padel::sim {

using application::PointerEvent;

namespace {
constexpr std::uint64_t kBootDelayMs = 600;
}

std::unique_ptr<SimApp> SimApp::create(i18n::Locale locale, std::string& error) {
  std::unique_ptr<SimApp> app(new SimApp());
  app->display = SdlDisplay::create(error);
  if (!app->display) {
    return nullptr;
  }
  // The language lives in the settings store; --locale seeds it before the first boot.
  core::Settings seeded = core::defaultSettings();
  seeded.locale = i18n::localeTag(locale);
  app->world.settings.record = core::toStored(seeded);
  ui::ViewContext context;
  app->ui = std::make_unique<ui::UiHost>(app->display->display(), app->world.controller, context);
  app->ui->setRetryInit([raw = app.get()] { raw->restart(); });
  return app;
}

void SimApp::startBoot(std::optional<std::string> initFailCode) {
  initFailCode_ = std::move(initFailCode);
  world.clock.thaw();
  world.controller.start();
  initAtMs_ = world.clock.nowMs() + kBootDelayMs;
  initPending_ = true;
}

void SimApp::restart() { startBoot(std::nullopt); }  // a retry assumes the fault was transient

const char* SimApp::helpText() {
  return "simulator mock controls (not product UI):\n"
         "  P pairing succeeds   U pairing with an unsupported host   X pairing fails\n"
         "  N accept last report R reject last report   A toggle auto-accept\n"
         "  L link down   K link up (known host)   E link error\n"
         "  G forget host   C next locale\n"
         "  B battery 82% -> 8% -> unavailable   W toggle settings write fault\n"
         "  Z reboot (same bond and settings)   J skip ahead 60 s\n";
}

void SimApp::handleKey(int sym) {
  switch (sym) {
    case SDLK_p: world.pairingSucceeds(); break;
    case SDLK_u: world.pairingSucceeds(true); break;
    case SDLK_x: world.pairingFails(); break;
    case SDLK_n: world.acceptLast(); break;
    case SDLK_r: world.rejectLast(); break;
    case SDLK_a: world.setAutoAccept(!world.hid.autoAccept); break;
    case SDLK_l: world.linkDown(); break;
    case SDLK_k: world.linkUp(); break;
    case SDLK_e: world.linkError(); break;
    case SDLK_g: world.controller.operatorForgetHost(true); break;
    case SDLK_c: {
      const auto next = static_cast<i18n::Locale>((static_cast<int>(ui->locale()) + 1) %
                                                  static_cast<int>(i18n::kLocaleCount));
      ui->setLocale(next);
      std::printf("locale %s\n", i18n::localeTag(next));
      break;
    }
    case SDLK_b: {
      static constexpr int kSteps = 3;
      batteryStep_ = (batteryStep_ + 1) % kSteps;
      world.controller.onBattery(batteryStep_ == 0 ? std::optional<int>(82)
                                 : batteryStep_ == 1 ? std::optional<int>(8)
                                                     : std::nullopt);
      break;
    }
    case SDLK_w:
      world.settings.failSave = !world.settings.failSave;
      std::printf("settings write fault %s\n", world.settings.failSave ? "on" : "off");
      break;
    case SDLK_z:
      std::printf("reboot\n");
      startBoot(std::nullopt);  // a cold start on the same bond and settings stores
      break;
    case SDLK_j: world.clock.skip(60000); break;
    default: break;
  }
}

bool SimApp::pumpEvents() {
  SDL_Event e;
  while (SDL_PollEvent(&e) != 0) {
    int x = 0;
    int y = 0;
    switch (e.type) {
      case SDL_QUIT: return false;
      case SDL_KEYDOWN: handleKey(e.key.keysym.sym); break;
      case SDL_MOUSEBUTTONDOWN:
      case SDL_MOUSEBUTTONUP:
        if (e.button.which == SDL_TOUCH_MOUSEID || e.button.button != SDL_BUTTON_LEFT) break;
        display->toLogical(e.button.x, e.button.y, x, y);
        ui->pointer(e.type == SDL_MOUSEBUTTONDOWN ? PointerEvent::Kind::Down : PointerEvent::Kind::Up, 0, x, y);
        break;
      case SDL_MOUSEMOTION:
        if (e.motion.which == SDL_TOUCH_MOUSEID || (e.motion.state & SDL_BUTTON_LMASK) == 0) break;
        display->toLogical(e.motion.x, e.motion.y, x, y);
        ui->pointer(PointerEvent::Kind::Move, 0, x, y);
        break;
      case SDL_FINGERDOWN:
      case SDL_FINGERUP:
      case SDL_FINGERMOTION: {
        x = static_cast<int>(e.tfinger.x * kScreenWidth);
        y = static_cast<int>(e.tfinger.y * kScreenHeight);
        const int id = static_cast<int>(e.tfinger.fingerId) + 1;  // 0 is the mouse
        const auto kind = e.type == SDL_FINGERDOWN ? PointerEvent::Kind::Down
                          : e.type == SDL_FINGERUP ? PointerEvent::Kind::Up
                                                   : PointerEvent::Kind::Move;
        ui->pointer(kind, id, x, y);
        break;
      }
      default: break;
    }
  }
  return true;
}

void SimApp::frame() {
  const std::uint64_t now = world.clock.nowMs();
  if (initPending_ && now >= initAtMs_) {
    initPending_ = false;
    if (initFailCode_) {
      world.initFail(*initFailCode_);
    } else {
      world.initOk();
    }
  }
  if (!world.clock.frozen()) {
    world.controller.tick();  // fixture captures stay at their scripted instant
  }
  ui->refresh(now);
  lv_refr_now(display->display());
}

bool SimApp::capture(const std::string& path) const {
  return writePng(path, display->frame(), display->frameWidth(), display->frameHeight(), display->frameStride());
}

}  // namespace padel::sim
