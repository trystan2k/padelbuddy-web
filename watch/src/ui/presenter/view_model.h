#pragma once

// Immutable, score-free render model. Nothing here can carry a score, a set, a game
// or an acknowledgement: the HID screens have no such fields to draw.

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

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
  Back,
  Chevron,
  Link,
  Sync,
  Globe,
  Sun,
  Clock,
  Vibrate,
  Info,
  RadioOff,
  RadioOn,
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
  OpenSettings,  // Settings secondary action and the compact footer icon
  Back,
  OpenPage,      // arg: core::Route of the page
  Pick,          // arg: option index on the open page
  Lock,
};

struct ActionView {
  std::string label;
  Command command = Command::None;
  bool enabled = true;  // false: shown, inert
  int arg = 0;          // OpenPage / Pick payload
};

struct StatusView {
  bool visible = false;
  Icon icon = Icon::None;
  std::string label;
  std::uint32_t ink = 0;
  std::string battery;  // localized "82%"
  int batteryPercent = 0;
  bool batteryAvailable = true;  // false: "—" and an empty outline, never an invented level
  bool batteryLow = false;       // at or below the low-battery threshold: coral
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

// Settings list or option page. Rows show icon, label, value and chevron; options are
// radio rows. Disabled entries stay visible and inert.
struct ListRow {
  Icon icon = Icon::None;
  std::string label;
  std::string value;
  bool chevron = false;
  bool enabled = true;
  Command command = Command::None;
  int arg = 0;
};

struct ListOption {
  std::string label;
  std::string sublabel;  // locale tag, or the reason a row is disabled
  bool selected = false;
  bool enabled = true;
};

struct ListView {
  enum class Layout : std::uint8_t { Rows, Options, Language, Modes };
  Layout layout = Layout::Rows;
  std::string title;
  std::string backLabel;  // hidden label of the back button (common.back)
  std::string summaryLabel;  // Modes: the active-connection card, read-only
  std::string summaryValue;
  std::vector<ListRow> rows;
  std::vector<ListOption> options;
  std::optional<ToastView> toast;
};

struct ViewModel {
  enum class Kind : std::uint8_t { Message, Remote, List, Off };
  Kind kind = Kind::Message;
  StatusView status;
  MessageView message;
  RemoteView remote;
  ListView list;
  bool dimmed = false;  // scrim over the current screen, plus the wake hint
  std::string wakeHint;
};

}  // namespace padel::ui
