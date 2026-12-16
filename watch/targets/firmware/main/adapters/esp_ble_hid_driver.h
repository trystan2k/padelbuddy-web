#pragma once

#include <functional>
#include <memory>

#include "adapters/ble_hid_driver.h"

namespace padel::firmware {

// Bluedroid + esp_hidd BLE HID keyboard. Thin glue: it starts the stack, advertises as
// "Padel Remote-XXXX", gates pairing and reconnect on the advertising mode, and turns stack
// callbacks into DriverEvents. Every callback only posts to a bounded queue; poll() hands the
// events to the owner task, which is the only one that touches the controller or LVGL.
//
// Bonds live in the stack's own storage (the default `nvs` partition), never in the
// `padelcfg` settings partition. This class never erases either.
class EspBleHidDriver : public BleHidDriver {
 public:
  using Sink = std::function<void(const DriverEvent&)>;

  EspBleHidDriver();
  ~EspBleHidDriver() override;

  void initialize() override;
  void startAdvertising(AdvertisingMode mode) override;
  void stopAdvertising() override;
  void disconnect() override;
  void deleteBond(const ports::PeerId& peer) override;
  std::optional<ports::PeerId> bondedPeer() const override;
  void sendReport(std::uint32_t token, const hid_v2::Report& report) override;

  // Owner task: deliver queued stack events to `sink`, and fail an init that never finishes.
  void poll(const Sink& sink);

 struct Impl;  // stack callbacks reach it through a file-local pointer

 private:
  std::unique_ptr<Impl> impl_;
};

}  // namespace padel::firmware
