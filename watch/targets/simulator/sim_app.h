#pragma once

#include <memory>
#include <optional>
#include <string>

#include "sdl_display.h"
#include "sim_world.h"
#include "ui/screens/ui_host.h"

namespace padel::sim {

// The interactive host: SDL window + LVGL display, the simulated world, the UI host,
// SDL mouse/touch bound to the shared pointer path and the simulator-only mock keys.
class SimApp {
 public:
  static std::unique_ptr<SimApp> create(i18n::Locale locale, std::string& error);

  SimWorld world;
  std::unique_ptr<SdlDisplay> display;
  std::unique_ptr<ui::UiHost> ui;

  // Normal start: mock startup after a short delay (or a hardware failure), then no bond.
  void startBoot(std::optional<std::string> initFailCode);
  // Handle queued SDL events. Returns false once the window asked to close.
  bool pumpEvents();
  // Advance boot, render, present.
  void frame();
  bool capture(const std::string& path) const;
  static const char* helpText();

 private:
  SimApp() = default;
  void handleKey(int sym);
  void restart();

  std::optional<std::string> initFailCode_;
  std::uint64_t initAtMs_ = 0;
  bool initPending_ = false;
  int batteryStep_ = 0;
};

}  // namespace padel::sim
