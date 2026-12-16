#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace padel::firmware {

// What a write to a Client Characteristic Configuration descriptor means. The value is a 2-byte
// little-endian bit field: bit 0 notifications, bit 1 indications, the rest reserved. esp_hidd
// sends an input report whenever its low byte is non-zero, so either bit makes the host usable.
enum class CccChange : std::uint8_t {
  Ignored,   // not a CCCD-sized write
  Enabled,   // notifications and/or indications on
  Disabled,  // both off
};

inline CccChange decodeCccWrite(const std::uint8_t* value, std::size_t length) {
  if (value == nullptr || length != 2) {
    return CccChange::Ignored;
  }
  const std::uint16_t bits = static_cast<std::uint16_t>(value[0] | (value[1] << 8));
  return (bits & 0x0003u) != 0 ? CccChange::Enabled : CccChange::Disabled;  // reserved bits do not count
}

// Which input-report descriptors (by attribute handle) currently have a subscription. One host
// turning one descriptor off must not cancel another it still has on. Before the link is announced
// as usable this decides readiness; once it is announced, a later disable changes nothing here:
// the stack refuses a send with no subscription, and the controller already handles a refused
// report (not sent, or uncertain), so there is no retry and no second link event.
class SubscriptionSet {
 public:
  void apply(std::uint16_t handle, CccChange change) {
    if (change == CccChange::Ignored) {
      return;
    }
    for (std::size_t i = 0; i < count_; ++i) {
      if (handles_[i] == handle) {
        if (change == CccChange::Disabled) {
          handles_[i] = handles_[--count_];
        }
        return;
      }
    }
    if (change == CccChange::Enabled && count_ < handles_.size()) {
      handles_[count_++] = handle;
    }
  }
  bool any() const { return count_ > 0; }
  void clear() { count_ = 0; }

 private:
  std::array<std::uint16_t, 8> handles_{};
  std::size_t count_ = 0;
};

}  // namespace padel::firmware
