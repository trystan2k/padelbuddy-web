#pragma once

// Safe local diagnostic codes. Serial log and the hwfail screen show these and nothing else
// about a fault: no addresses, keys or raw driver errors.

namespace padel::firmware::fault {

inline constexpr const char* kDisplayInit = "E-LCD01";      // display/LVGL init failed: no UI possible
inline constexpr const char* kPanelPower = "E-LCD02";       // a panel power call failed: disarm
inline constexpr const char* kTouchInit = "E-TP01";         // touch init failed: hwfail screen, disarmed
inline constexpr const char* kPmic = "E-PM01";              // PMIC probe failed or no battery: battery shows unavailable
inline constexpr const char* kStorage = "E-NV01";           // settings partition erased and re-initialized, or unusable (degraded)
inline constexpr const char* kHidUnavailable = "E-HID00";   // no BLE HID in this build (pairing refused)
inline constexpr const char* kHidStack = "E-HID02";         // the BLE stack or HID service failed to start
inline constexpr const char* kHidReconnect = "E-HID01";     // known-host reconnect gave up after the bounded backoff

}  // namespace padel::firmware::fault
