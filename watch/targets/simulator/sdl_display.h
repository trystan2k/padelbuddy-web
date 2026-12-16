#pragma once

#include <SDL.h>

#include <cstdint>
#include <memory>
#include <string>

#include "lvgl.h"

namespace padel::sim {

inline constexpr int kScreenWidth = 410;
inline constexpr int kScreenHeight = 502;

// Thin SDL2 window/texture adapter. LVGL renders into a full-size software
// framebuffer owned here; the composed buffer is copied to an SDL texture, so
// headless capture never depends on the GPU, window decorations or screen readback.
class SdlDisplay {
 public:
  // Returns nullptr and fills `error` when SDL or the window cannot be created.
  static std::unique_ptr<SdlDisplay> create(std::string& error);
  ~SdlDisplay();
  SdlDisplay(const SdlDisplay&) = delete;
  SdlDisplay& operator=(const SdlDisplay&) = delete;

  lv_display_t* display() const { return display_; }
  SDL_Window* window() const { return window_; }

  // The composed LVGL frame (XRGB8888, stride in bytes).
  const std::uint8_t* frame() const { return drawBuffer_->data; }
  std::uint32_t frameStride() const { return drawBuffer_->header.stride; }
  std::uint32_t frameWidth() const { return drawBuffer_->header.w; }
  std::uint32_t frameHeight() const { return drawBuffer_->header.h; }

  // Window pixel to the 410 x 502 logical screen (identity at 1x).
  void toLogical(int windowX, int windowY, int& x, int& y) const;

  // Copy the composed frame to the window.
  void present();

 private:
  SdlDisplay() = default;
  static void flush(lv_display_t* display, const lv_area_t* area, std::uint8_t* pixels);

  SDL_Window* window_ = nullptr;
  SDL_Renderer* renderer_ = nullptr;
  SDL_Texture* texture_ = nullptr;
  lv_display_t* display_ = nullptr;
  lv_draw_buf_t* drawBuffer_ = nullptr;
};

}  // namespace padel::sim
