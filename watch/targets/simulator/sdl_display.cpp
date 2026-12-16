#include "sdl_display.h"

namespace padel::sim {

std::unique_ptr<SdlDisplay> SdlDisplay::create(std::string& error) {
  if (SDL_InitSubSystem(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) {
    error = std::string("SDL_Init: ") + SDL_GetError();
    return nullptr;
  }
  std::unique_ptr<SdlDisplay> self(new SdlDisplay());
  self->window_ = SDL_CreateWindow("Padel Watch Remote", SDL_WINDOWPOS_CENTERED,
                                   SDL_WINDOWPOS_CENTERED, kScreenWidth, kScreenHeight,
                                   SDL_WINDOW_SHOWN);
  if (self->window_ == nullptr) {
    error = std::string("SDL_CreateWindow: ") + SDL_GetError();
    return nullptr;
  }
  // Software renderer at 1x: output is identical on any host, including SDL's dummy driver.
  self->renderer_ = SDL_CreateRenderer(self->window_, -1, SDL_RENDERER_SOFTWARE);
  if (self->renderer_ == nullptr) {
    error = std::string("SDL_CreateRenderer: ") + SDL_GetError();
    return nullptr;
  }
  SDL_RenderSetLogicalSize(self->renderer_, kScreenWidth, kScreenHeight);
  self->texture_ = SDL_CreateTexture(self->renderer_, SDL_PIXELFORMAT_XRGB8888,
                                     SDL_TEXTUREACCESS_STREAMING, kScreenWidth, kScreenHeight);
  if (self->texture_ == nullptr) {
    error = std::string("SDL_CreateTexture: ") + SDL_GetError();
    return nullptr;
  }

  self->display_ = lv_display_create(kScreenWidth, kScreenHeight);
  lv_display_set_color_format(self->display_, LV_COLOR_FORMAT_XRGB8888);
  self->drawBuffer_ =
      lv_draw_buf_create(kScreenWidth, kScreenHeight, LV_COLOR_FORMAT_XRGB8888, 0);
  if (self->display_ == nullptr || self->drawBuffer_ == nullptr) {
    error = "LVGL display or frame buffer allocation failed";
    return nullptr;
  }
  lv_display_set_draw_buffers(self->display_, self->drawBuffer_, nullptr);
  lv_display_set_render_mode(self->display_, LV_DISPLAY_RENDER_MODE_DIRECT);
  lv_display_set_user_data(self->display_, self.get());
  lv_display_set_flush_cb(self->display_, &SdlDisplay::flush);
  return self;
}

SdlDisplay::~SdlDisplay() {
  if (display_ != nullptr) {
    lv_display_delete(display_);
  }
  if (drawBuffer_ != nullptr) {
    lv_draw_buf_destroy(drawBuffer_);
  }
  if (texture_ != nullptr) {
    SDL_DestroyTexture(texture_);
  }
  if (renderer_ != nullptr) {
    SDL_DestroyRenderer(renderer_);
  }
  if (window_ != nullptr) {
    SDL_DestroyWindow(window_);
  }
  SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_EVENTS);
}

void SdlDisplay::toLogical(int windowX, int windowY, int& x, int& y) const {
  float lx = 0;
  float ly = 0;
  SDL_RenderWindowToLogical(renderer_, windowX, windowY, &lx, &ly);
  x = static_cast<int>(lx);
  y = static_cast<int>(ly);
}

void SdlDisplay::present() {
  SDL_UpdateTexture(texture_, nullptr, drawBuffer_->data, static_cast<int>(frameStride()));
  SDL_RenderClear(renderer_);
  SDL_RenderCopy(renderer_, texture_, nullptr, nullptr);
  SDL_RenderPresent(renderer_);
}

void SdlDisplay::flush(lv_display_t* display, const lv_area_t* /*area*/, std::uint8_t* /*pixels*/) {
  // DIRECT mode: LVGL already composed into the full frame buffer.
  if (lv_display_flush_is_last(display)) {
    static_cast<SdlDisplay*>(lv_display_get_user_data(display))->present();
  }
  lv_display_flush_ready(display);
}

}  // namespace padel::sim
