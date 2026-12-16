#include "ui/presenter/presenter.h"

#include <algorithm>

#include "design_tokens.gen.h"

namespace padel::ui {

namespace {

using core::Feedback;
using core::Phase;
using i18n::Key;
using i18n::Locale;
using namespace padel::tokens;

std::string text(Locale locale, Key key) { return i18n::rawText(locale, key); }

StatusView status(const core::RemoteState& s, Locale locale) {
  StatusView v;
  if (s.phase == Phase::Booting || s.phase == Phase::InitFailed) {
    return v;  // no status bar until the link layer exists
  }
  v.visible = true;
  switch (s.phase) {
    case Phase::Pairing:
      v.icon = Icon::Spinner;
      v.label = text(locale, Key::ConnectionConnecting);
      v.ink = kColorWarningBase;
      break;
    case Phase::Reconnecting:
      v.icon = Icon::Spinner;
      v.label = text(locale, Key::ConnectionReconnecting);
      v.ink = kColorWarningBase;
      break;
    case Phase::Paired:
    case Phase::VerifyPwa:
      v.icon = Icon::Bluetooth;
      v.label = text(locale, Key::ConnectionBluetooth);
      v.ink = kColorTextSecondary;
      break;
    case Phase::Main:
      if (s.linkUsable) {
        v.icon = Icon::Bluetooth;
        v.label = text(locale, Key::ConnectionBluetooth);
        v.ink = kColorTextSecondary;
        break;
      }
      [[fallthrough]];
    default:
      v.icon = Icon::NoLink;
      v.label = text(locale, Key::ConnectionDisconnected);
      v.ink = kColorErrorBase;
      break;
  }
  if (s.batteryPercent) {
    v.batteryPercent = *s.batteryPercent;
    v.batteryLow = *s.batteryPercent <= kDefaultsLowBatteryPercent;
    v.battery = *i18n::format(locale, Key::BatteryPercent,
                              {{i18n::Placeholder::Percent, std::to_string(*s.batteryPercent)}});
  } else {
    v.batteryAvailable = false;
    v.battery = "—";  // no reading: never an invented level
  }
  return v;
}

ActionView action(Locale locale, Key label, Command command, bool enabled = true) {
  return {text(locale, label), command, enabled};
}

MessageView message(const core::RemoteState& s, const ViewContext& c, Locale l) {
  MessageView m;
  m.ring = kColorLine1;
  m.iconInk = kColorTextSecondary;
  switch (s.phase) {
    case Phase::Booting:
      m.icon = Icon::Product;
      m.iconInk = kColorTextPrimary;
      m.ring = kColorSurface3;
      m.title = kProductTitle;
      m.body = text(l, Key::StartupLoading);
      m.loadingBar = true;
      break;
    case Phase::InitFailed:
      m.icon = Icon::Chip;
      m.iconInk = m.ring = kColorErrorBase;
      m.halo = kColorErrorBg;
      m.title = text(l, Key::StartupFailed);
      m.body = *i18n::format(l, Key::StartupHardwareErrorCode,
                             {{i18n::Placeholder::Code, s.diagnosticCode}});
      m.primary = action(l, Key::CommonRetry, Command::RetryInit);
      break;
    case Phase::NoBond:
      m.icon = Icon::Bluetooth;
      m.title = text(l, Key::ConnectionPair);
      m.body = text(l, Key::ConnectionPairingInstructions);
      m.chip = c.deviceName;
      m.primary = action(l, Key::ConnectionPair, Command::Pair);
      break;
    case Phase::Pairing:
      m.icon = Icon::Bluetooth;
      m.ring = kColorSurface3;
      m.ringArc = kColorWarningBase;
      m.title = text(l, Key::ConnectionPairing);
      m.body = text(l, Key::ConnectionPairingInstructions);
      m.chip = c.deviceName;
      m.secondary = action(l, Key::CommonCancel, Command::CancelPairing);
      break;
    case Phase::Paired:
      m.icon = Icon::Check;
      m.iconInk = m.ring = kColorSuccessBase;
      m.halo = kColorSuccessBg;
      m.title = text(l, Key::ConnectionPairingSuccess);
      m.chip = c.deviceName;
      m.primary = action(l, Key::CommonOk, Command::None);  // advances when the link accepts the neutral report
      break;
    case Phase::PairFailed:
      m.icon = Icon::Close;
      m.iconInk = m.ring = kColorErrorBase;
      m.halo = kColorErrorBg;
      m.title = text(l, Key::ConnectionPairingFailed);
      m.body = text(l, Key::ConnectionForgetIpad);
      m.primary = action(l, Key::CommonRetry, Command::Pair);
      m.secondary = action(l, Key::CommonCancel, Command::CancelPairing);
      break;
    case Phase::PairTimeout:
      m.icon = Icon::Timer;
      m.iconInk = m.ring = kColorWarningBase;
      m.halo = kColorWarningBg;
      m.title = text(l, Key::ConnectionPairingTimeout);
      m.primary = action(l, Key::CommonRetry, Command::Pair);
      m.secondary = action(l, Key::CommonCancel, Command::CancelPairing);
      break;
    case Phase::VerifyPwa:
      m.icon = Icon::Keyboard;
      m.title = text(l, Key::ConnectionVerifyPwa);
      m.body = text(l, Key::ConnectionBleConnected);  // Bluetooth connected, never "app ready"
      m.chip = c.deviceName;
      m.primary = action(l, Key::CommonConfirm, Command::ConfirmPwa);
      m.secondary = action(l, Key::CommonCancel, Command::CancelPwa);
      break;
    case Phase::Reconnecting:
      m.icon = Icon::Bluetooth;
      m.iconInk = kColorWarningBase;
      m.ring = kColorSurface3;
      m.ringArc = kColorWarningBase;
      m.title = text(l, Key::ConnectionReconnecting);
      m.body = text(l, Key::ControlLocked);
      m.secondary = action(l, Key::SettingsTitle, Command::OpenSettings);
      break;
    case Phase::LinkLost:
      m.icon = Icon::NoLink;
      m.iconInk = m.ring = kColorErrorBase;
      m.halo = kColorErrorBg;
      m.title = text(l, Key::ConnectionError);
      m.body = text(l, Key::ControlLocked);
      m.primary = action(l, Key::CommonRetry, Command::RetryLink);
      m.secondary = action(l, Key::SettingsTitle, Command::OpenSettings);
      break;
    case Phase::Main:
      break;
  }
  return m;
}

std::optional<core::Target> targetFor(hid_v2::Action a) {
  switch (a) {
    case hid_v2::Action::AddPointA: return core::Target::ButtonAPlus;
    case hid_v2::Action::RemovePointA: return core::Target::ButtonAMinus;
    case hid_v2::Action::AddPointB: return core::Target::ButtonBPlus;
    case hid_v2::Action::RemovePointB: return core::Target::ButtonBMinus;
  }
  return std::nullopt;
}

std::optional<ToastView> toast(const core::RemoteState& s, Locale l) {
  switch (s.feedback) {
    case Feedback::Sent:
      return ToastView{Icon::Upload, text(l, Key::FeedbackSent), kColorSurface3, kColorTextPrimary};
    case Feedback::NotSent:
      return ToastView{Icon::Close, text(l, Key::FeedbackNotSent), kColorErrorBg, kColorErrorInk};
    case Feedback::Uncertain:
      return ToastView{Icon::Alert, text(l, Key::FeedbackUncertain), kColorWarningBg, kColorWarningInk};
    case Feedback::Busy:
      return ToastView{Icon::Timer, text(l, Key::FeedbackBusy), kColorSurface3, kColorTextPrimary};
    case Feedback::BatteryLow:
      return ToastView{Icon::Alert, text(l, Key::BatteryLow), kColorErrorBg, kColorErrorInk};
    case Feedback::SaveFailed:  // shown at the bottom of the settings list only
    case Feedback::None:
      return std::nullopt;
  }
  return std::nullopt;
}

RemoteView remote(const core::RemoteState& s, const ViewContext& c, Locale l) {
  RemoteView r;
  if (s.linkUsable) {
    r.tag = text(l, Key::ModeRemoteOnly);
    r.tagInk = kColorTextSecondary;
    r.tagBg = kColorSurface3;
  } else {
    r.tag = text(l, Key::ConnectionDisconnected);
    r.tagInk = kColorErrorInk;
    r.tagBg = kColorErrorBg;
  }
  r.controlsEnabled = s.linkUsable && s.armed && !s.busy && !s.uncertain;
  r.controlsBlocked = s.linkUsable && s.armed && s.busy;
  // With no usable link there is nothing to unlock, so the armed footer stays up.
  r.footer = (s.linkUsable && !s.armed) ? Footer::HoldToUnlock : Footer::DimSettings;
  r.holdLabel = text(l, Key::ControlHoldToUnlock);
  r.holdActive = s.holdActive;
  if (s.operatorCheckReady) {
    // The neutral report went through but the send's outcome is still unknown: the operator
    // checks the PWA and confirms. No score, no replay, no arming.
    r.check = action(l, Key::CommonConfirm, Command::ConfirmPwa);
    r.footer = Footer::OperatorCheck;
  }
  if (s.holdActive && c.nowMs >= s.holdStartMs) {
    const std::uint64_t held = c.nowMs - s.holdStartMs;
    r.holdProgressPermille = static_cast<int>(std::min<std::uint64_t>(1000, held * 1000 / kMotionHold));
  }
  r.toast = toast(s, l);
  r.pressed = s.pressed;
  if (s.inFlight) {
    r.pending = targetFor(*s.inFlight);
  }
  r.settingsLabel = text(l, Key::SettingsTitle);
  r.dimLabel = text(l, Key::ControlDim);
  r.teamA = text(l, Key::TeamA);
  r.teamB = text(l, Key::TeamB);
  return r;
}

std::string percentText(Locale l, int value) {
  return *i18n::format(l, Key::SettingsPercent, {{i18n::Placeholder::Percent, std::to_string(value)}});
}

// Under a minute in seconds, otherwise whole minutes; 0 is "Never".
std::string durationText(Locale l, int seconds) {
  if (seconds == core::kSleepNever) {
    return text(l, Key::SettingsNever);
  }
  if (seconds < 60) {
    return *i18n::format(l, Key::SettingsSeconds, {{i18n::Placeholder::Seconds, std::to_string(seconds)}});
  }
  return *i18n::format(l, Key::SettingsMinutes, {{i18n::Placeholder::Minutes, std::to_string(seconds / 60)}});
}

Key localeName(const std::string& tag) {
  if (tag == core::kLocaleEnglish) return Key::LocaleEn;
  if (tag == core::kLocalePortuguese) return Key::LocalePtBR;
  return Key::LocaleEsES;
}

ListRow row(Icon icon, std::string label, std::string value, bool chevron, Command command = Command::None,
            int arg = 0, bool enabled = true) {
  return {icon, std::move(label), std::move(value), chevron, enabled, command, arg};
}

core::SettingOption optionOf(core::Route route) {
  switch (route) {
    case core::Route::Brightness: return core::SettingOption::Brightness;
    case core::Route::DimBrightness: return core::SettingOption::DimBrightness;
    case core::Route::DimTimeout: return core::SettingOption::DimTimeout;
    default: return core::SettingOption::SleepTimeout;
  }
}

ListView list(const core::RemoteState& s, const ViewContext& c, Locale l, const StatusView& link) {
  ListView v;
  v.backLabel = text(l, Key::CommonBack);
  const auto& cfg = s.settings;
  const auto page = [](core::Route r) { return static_cast<int>(r); };
  switch (s.route) {
    case core::Route::Settings:
      v.title = text(l, Key::SettingsTitle);
      // Connection is drawn but inert here; its screen is a later slice.
      v.rows.push_back(row(Icon::Link, text(l, Key::SettingsConnection), link.label, true));
      v.rows.push_back(row(Icon::Sync, text(l, Key::SettingsMode), text(l, Key::SettingsModeRemoteOnly), true,
                           Command::OpenPage, page(core::Route::Mode)));
      v.rows.push_back(row(Icon::Globe, text(l, Key::SettingsLanguage), text(l, localeName(cfg.locale)), true,
                           Command::OpenPage, page(core::Route::Language)));
      v.rows.push_back(row(Icon::Sun, text(l, Key::SettingsBrightness), percentText(l, cfg.brightnessPercent),
                           true, Command::OpenPage, page(core::Route::Brightness)));
      v.rows.push_back(row(Icon::Dim, text(l, Key::SettingsDimBrightness),
                           percentText(l, cfg.dimBrightnessPercent), true, Command::OpenPage,
                           page(core::Route::DimBrightness)));
      v.rows.push_back(row(Icon::Clock, text(l, Key::SettingsDimTimeout), durationText(l, cfg.dimAfterSec), true,
                           Command::OpenPage, page(core::Route::DimTimeout)));
      v.rows.push_back(row(Icon::Clock, text(l, Key::SettingsSleepTimeout), durationText(l, cfg.sleepAfterSec),
                           true, Command::OpenPage, page(core::Route::SleepTimeout)));
      v.rows.push_back(row(Icon::Vibrate, text(l, Key::SettingsHaptics), text(l, Key::CommonUnavailable), false,
                           Command::None, 0, false));
      v.rows.push_back(row(Icon::Lock, text(l, Key::ControlLock), "", false, Command::Lock));
      v.rows.push_back(row(Icon::Info, text(l, Key::SettingsAbout), c.firmwareVersion, true, Command::OpenPage,
                           page(core::Route::About)));
      break;
    case core::Route::Language: {
      v.layout = ListView::Layout::Language;
      v.title = text(l, Key::SettingsLanguage);
      for (const char* tag : {core::kLocaleSpanish, core::kLocaleEnglish, core::kLocalePortuguese}) {
        v.options.push_back({text(l, localeName(tag)), tag, cfg.locale == tag, true});
      }
      break;
    }
    case core::Route::Mode:
      // A HID-only build: Remote only is the one active and selectable option. Automatic and
      // Synchronized stay visible and disabled, with the reason, and never run.
      v.layout = ListView::Layout::Modes;
      v.title = text(l, Key::SettingsMode);
      v.summaryLabel = text(l, Key::SettingsModeEffective);
      v.summaryValue = text(l, Key::SettingsModeRemoteOnly);
      v.options.push_back({text(l, Key::SettingsModeAutomatic), text(l, Key::SettingsModeUnavailable), false, false});
      v.options.push_back(
          {text(l, Key::SettingsModeSynchronized), text(l, Key::SettingsModeUnavailable), false, false});
      v.options.push_back({text(l, Key::SettingsModeRemoteOnly), text(l, Key::SettingsModeHidHint), true, true});
      break;
    case core::Route::About:
      v.title = text(l, Key::SettingsAbout);
      v.rows.push_back(row(Icon::Info, text(l, Key::SettingsFirmwareVersion), c.firmwareVersion, false));
      v.rows.push_back(row(Icon::Bluetooth, text(l, Key::ConnectionBluetooth), c.deviceName, false));
      break;
    default: {
      const core::SettingOption option = optionOf(s.route);
      v.layout = ListView::Layout::Options;
      v.title = text(l, s.route == core::Route::Brightness       ? Key::SettingsBrightness
                        : s.route == core::Route::DimBrightness  ? Key::SettingsDimBrightness
                        : s.route == core::Route::DimTimeout     ? Key::SettingsDimTimeout
                                                                 : Key::SettingsSleepTimeout);
      const bool percent = option == core::SettingOption::Brightness || option == core::SettingOption::DimBrightness;
      for (const int value : core::optionValues(option)) {
        ListOption o;
        o.label = percent ? percentText(l, value) : durationText(l, value);
        o.selected = value == core::optionCurrent(option, cfg);
        o.enabled = core::optionEnabled(option, value, cfg);
        if (value == core::kSleepNever) {
          o.sublabel = text(l, Key::CommonUnavailable);
        }
        v.options.push_back(std::move(o));
      }
      break;
    }
  }
  if (s.feedback == Feedback::SaveFailed) {
    v.toast = ToastView{Icon::Alert, text(l, Key::SettingsSaveFailed), kColorErrorBg, kColorErrorInk};
  }
  return v;
}

}  // namespace

ViewModel present(const core::RemoteState& state, const ViewContext& context) {
  ViewModel vm;
  const Locale l = i18n::parseLocale(state.settings.locale.c_str());
  vm.status = status(state, l);
  if (state.display == core::DisplayState::Asleep) {
    vm.kind = ViewModel::Kind::Off;  // black frame, no widget
    vm.status = {};
    return vm;
  }
  if (state.route != core::Route::None) {
    vm.kind = ViewModel::Kind::List;
    vm.list = list(state, context, l, vm.status);
    vm.status = {};  // list screens have no status bar
  } else if (state.phase == Phase::Main) {
    vm.kind = ViewModel::Kind::Remote;
    vm.remote = remote(state, context, l);
  } else {
    vm.kind = ViewModel::Kind::Message;
    vm.message = message(state, context, l);
  }
  if (state.display == core::DisplayState::Dimmed) {
    vm.dimmed = true;
    vm.wakeHint = text(l, Key::ControlWakeHint);
  }
  return vm;
}

}  // namespace padel::ui
