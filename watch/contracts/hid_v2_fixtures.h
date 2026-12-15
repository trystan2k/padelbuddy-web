// HID v2 keyboard contract fixtures. Mirror of hid-v2.json; a TS test keeps both in sync.
// Do not edit one without the other.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace hid_v2 {

constexpr std::uint8_t kUsagePage = 0x07;
constexpr std::size_t kReportLength = 8;

enum class Action : std::uint8_t {
  AddPointA,
  RemovePointA,
  AddPointB,
  RemovePointB,
};

using Report = std::array<std::uint8_t, kReportLength>;

struct Fixture {
  Action action;
  std::uint8_t usage;
  const char* domCode;
  Report downReport;
};

// Boot keyboard payload: modifiers=0, reserved=0, first key=usage, remaining keys=0.
constexpr std::array<Fixture, 4> kFixtures = {{
  {Action::AddPointA, 0x04, "KeyA", {0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00}},
  {Action::RemovePointA, 0x14, "KeyQ", {0x00, 0x00, 0x14, 0x00, 0x00, 0x00, 0x00, 0x00}},
  {Action::AddPointB, 0x05, "KeyB", {0x00, 0x00, 0x05, 0x00, 0x00, 0x00, 0x00, 0x00}},
  {Action::RemovePointB, 0x1A, "KeyW", {0x00, 0x00, 0x1A, 0x00, 0x00, 0x00, 0x00, 0x00}},
}};

// Neutral release: all zeros.
constexpr Report kNeutralReleaseReport = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

// Contract rules: no modifiers, no auto-repeat, no IME, no global Undo (U), no business ACK.

}  // namespace hid_v2
