#pragma once

// Immutable, score-free render model. Nothing here can carry a score, a set, a game
// or an acknowledgement: the HID screens have no such fields to draw.

#include <cstdint>
#include <optional>
#include <string>

#include "core/remote_state.h"

namespace padel::ui {

enum class Icon : std::uint8_t {
  None,
  Product,
  Bluetooth,
  Check,
  Close,
  Chip,
  Timer,
  NoLink,
  Keyboard,
  Spinner,
  Upload,
  Settings,
  Dim,
  Lock,
  Alert,
};

// Operator command a message button asks for. The UI never talks to the transport.
enum class Command : std::uint8_t {
  None,
  Pair,
  CancelPairing,
  ConfirmPwa,
  CancelPwa,
  RetryInit,
  RetryLink,
};

struct ActionView {
  std::string label;
  Command command = Command::None;
  bool enabled = true;  // false: shown, inert (Settings is out of this slice)
};

struct StatusView {
  bool visible = false;
  Icon icon = Icon::None;
  std::string label;
  std::uint32_t ink = 0;
  std::string battery;  // localized "82%"
  int batteryPercent = 0;
};

struct MessageView {
  Icon icon = Icon::None;
  std::uint32_t iconInk = 0;
  std::uint32_t ring = 0;
  std::uint32_t halo = 0;
  std::optional<std::uint32_t> ringArc;  // spinning arc colour
  std::string title;
  std::string body;
  std::string chip;  // device name, product data
  bool loadingBar = false;
  std::optional<ActionView> primary;
  std::optional<ActionView> secondary;
};

struct ToastView {
  Icon icon = Icon::None;
  std::string text;
  std::uint32_t bg = 0;
  std::uint32_t ink = 0;
};

enum class Footer : std::uint8_t { DimSettings, HoldToUnlock, OperatorCheck };

struct RemoteView {
  std::string tag;  // mode.remote_only or connection.disconnected
  std::uint32_t tagInk = 0;
  std::uint32_t tagBg = 0;
  bool controlsEnabled = false;
  bool controlsBlocked = false;  // armed, but an attempt is in flight: shown dimmed
  Footer footer = Footer::HoldToUnlock;
  std::string holdLabel;
  int holdProgressPermille = 0;
  bool holdActive = false;               // a hold is in progress: keep redrawing, even at zero progress
  std::optional<ActionView> check;      // operator check (Confirm) once uncertainty is neutralized
  std::optional<ToastView> toast;
  std::optional<core::Target> pressed;
  std::optional<core::Target> pending;  // button whose local attempt is in flight
  std::string settingsLabel;
  std::string dimLabel;
  std::string teamA;
  std::string teamB;
};

struct ViewModel {
  enum class Kind : std::uint8_t { Message, Remote };
  Kind kind = Kind::Message;
  StatusView status;
  MessageView message;
  RemoteView remote;
};

}  // namespace padel::ui
