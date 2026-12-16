#include "adapters/esp_touch_source.h"

namespace padel::firmware {

namespace {
constexpr std::uint8_t kMaxPoints = 2;
}

TouchRead EspTouchSource::read() {
  TouchRead sample;
  if (hw_.touch == nullptr) {
    return sample;  // NoSample: nothing is synthesized without a controller
  }
  if (esp_lcd_touch_read_data(hw_.touch) != ESP_OK) {
    sample.status = TouchRead::Status::Error;
    return sample;
  }
  esp_lcd_touch_point_data_t data[kMaxPoints] = {};
  std::uint8_t count = 0;
  if (esp_lcd_touch_get_data(hw_.touch, data, &count, kMaxPoints) != ESP_OK) {
    sample.status = TouchRead::Status::Error;
    return sample;
  }
  sample.status = TouchRead::Status::Ok;
  for (std::uint8_t i = 0; i < count && i < kMaxPoints; ++i) {
    sample.points.push_back({static_cast<int>(data[i].track_id), static_cast<int>(data[i].x),
                             static_cast<int>(data[i].y)});
  }
  return sample;
}

}  // namespace padel::firmware
