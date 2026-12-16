#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "hid_v2_fixtures.h"
#include "ports/bond_store.h"

namespace padel::firmware {

// What the BLE stack glue must offer, and nothing more. Commands never block: results come
// back later as DriverEvents, delivered to BleHidTransport::onDriverEvent on the owner task
// (a BLE callback only posts them). The portable policy above this port is host-tested with
// a fake; the ESP implementation is thin and lab-validated.
enum class AdvertisingMode : std::uint8_t {
  Open,    // any central may connect and pair: only inside the pairing window
  Bonded,  // only the bonded host may connect or raise security: known-host reconnect
};

struct DriverEvent {
  enum class Kind : std::uint8_t {
    Ready,             // stack and HID service are up
    InitFailed,        // code
    Connected,         // peer: a central connected, not yet encrypted
    Secured,           // peer, newBond, supported: link encrypted and usable for reports
    SecurityFailed,    // pairing or encryption failed; the link is closing
    Disconnected,      // the link is gone (any cause, including our own disconnect)
    AdvertisingEnded,  // advertising stopped without a connection (failure or timeout)
    ReportResult,      // token, ok: the local link took the report (ok) or refused it
  };
  Kind kind = Kind::Ready;
  ports::PeerId peer;   // opaque, never a raw address
  bool newBond = false; // Secured: a bond was created by this connection
  bool supported = true;  // Secured: encrypted and bonded, the only link this product uses
  std::uint32_t token = 0;
  bool ok = false;
  std::string code;  // safe local diagnostic only
};

class BleHidDriver {
 public:
  virtual ~BleHidDriver() = default;
  virtual void initialize() = 0;
  virtual void startAdvertising(AdvertisingMode mode) = 0;
  virtual void stopAdvertising() = 0;
  virtual void disconnect() = 0;
  // Removes the bond of this peer only. Never touches any other storage.
  virtual void deleteBond(const ports::PeerId& peer) = 0;
  // The single bonded host the stack holds, if any.
  virtual std::optional<ports::PeerId> bondedPeer() const = 0;
  // Hands one 8-byte keyboard input report to the stack. `token` comes back in the result.
  virtual void sendReport(std::uint32_t token, const hid_v2::Report& report) = 0;
};

}  // namespace padel::firmware
