#include "ui/screens/screens.h"

#include <algorithm>

#include "design_tokens.gen.h"

namespace padel::ui {

namespace {

using namespace padel::tokens;
using core::Target;
using theme::Text;

constexpr int kScreenW = 410;
constexpr int kScreenH = 502;
constexpr int kBandW = kScreenW - 2 * kSpaceBandInset;
constexpr int kBorder = 2;
constexpr int kBandInner = kSpaceMd + kBorder;  // content inset inside a band
constexpr int kBottomInset = kSpaceXxl;

void leftAlign(lv_obj_t* label) { lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_LEFT, 0); }
lv_obj_t* leftAlign2(lv_obj_t* label) {
  leftAlign(label);
  return label;
}

// --- status bar ---------------------------------------------------------------

void statusBar(lv_obj_t* parent, const StatusView& s, int phaseDeg) {
  if (!s.visible) {
    return;
  }
  const int cy = kSizeStatusBar - kSpaceLg;
  const int iconCx = kSpaceStatusInset + kIconStatus / 2;
  if (s.icon == Icon::Spinner) {
    spinnerArc(parent, {iconCx - kIconStatus / 2, cy - kIconStatus / 2, kIconStatus, kIconStatus}, s.ink,
               2, phaseDeg, false);
  } else {
    drawIcon(parent, s.icon, s.ink, kIconStatus, iconCx, cy);
  }
  const int labelX = kSpaceStatusInset + kIconStatus + kSpaceXs;
  leftAlign(text(parent, {labelX, cy - 12, 200, 24}, s.label, Text::Status, s.ink));

  // Battery: localized percent and a 27 x 14 outline with a proportional fill.
  const int outlineW = 27;
  const int outlineH = 14;
  const int outlineX = kScreenW - kSpaceStatusInset - outlineW;
  const std::uint32_t batteryInk = s.batteryLow ? kColorErrorBase : kColorTextSecondary;
  box(parent, {outlineX, cy - outlineH / 2, outlineW, outlineH}, kColorBg, 4, 2, batteryInk);
  if (s.batteryAvailable) {  // unavailable stays an empty outline, never an invented level
    const int fill = (outlineW - 6) * std::clamp(s.batteryPercent, 0, 100) / 100;
    box(parent, {outlineX + 3, cy - outlineH / 2 + 3, std::max(fill, 1), outlineH - 6}, batteryInk, 1);
  }
  lv_obj_t* pct = text(parent, {outlineX - kSpaceXs - 80, cy - 12, 80, 24}, s.battery, Text::Status, batteryInk);
  lv_obj_set_style_text_align(pct, LV_TEXT_ALIGN_RIGHT, 0);
}

// --- message screen ----------------------------------------------------------

void actionButton(lv_obj_t* parent, const ActionView& a, bool primary, Rect r, BuiltScreen& built) {
  if (primary) {
    box(parent, r, kColorTextPrimary, r.h / 2);
    text(parent, r, a.label, Text::ButtonLg, kColorBg);
  } else {
    box(parent, r, kColorBg, r.h / 2, kBorder, kColorLine1);
    text(parent, r, a.label, Text::Button, kColorTextSecondary);
  }
  HitRegion region;
  region.rect = r;
  if (a.enabled && a.command != Command::None) {
    region.kind = primary ? HitRegion::Kind::Primary : HitRegion::Kind::Secondary;
    region.command = a.command;
    region.arg = a.arg;
  } else {
    region.kind = HitRegion::Kind::Inert;  // shown, never acts
    region.target = Target::Other;
  }
  built.regions.push_back(region);
}

void messageScreen(lv_obj_t* parent, const ViewModel& vm, int phaseDeg, BuiltScreen& built) {
  const MessageView& m = vm.message;
  const int regionTop = vm.status.visible ? kSizeStatusBar : 0;

  // Actions are anchored to the bottom, primary above secondary.
  const int cx = kScreenW / 2;
  // The message layout is a 454 px tall column: below the status bar when there is one.
  const int bottom = regionTop + 454 - kBottomInset;
  int actionsTop = regionTop + 454 - kSpaceMd;
  Rect secondary{cx - kSizeSecondaryActionW / 2, bottom - kSizeSecondaryActionH, kSizeSecondaryActionW,
                 kSizeSecondaryActionH};
  Rect primary{cx - kSizePrimaryActionW / 2, bottom - kSizePrimaryActionH, kSizePrimaryActionW,
               kSizePrimaryActionH};
  if (m.secondary) {
    actionsTop = secondary.y;
    primary.y = secondary.y - kSpaceSm - kSizePrimaryActionH;
  }
  if (m.primary) {
    actionsTop = primary.y;
  }

  // Content block (ring, title, body, device chip) is centred above the actions.
  const lv_font_t* titleFont = theme::font(Text::Title);
  const lv_font_t* bodyFont = theme::font(Text::Body);
  const int titleLine = lv_font_get_line_height(titleFont);
  constexpr int kTitleW = 360;  // long titles wrap to a second line, like the reference
  int titleLines = 1;
  {
    lv_point_t size;
    lv_text_get_size(&size, m.title.c_str(), titleFont, 0, 0, kTitleW, LV_TEXT_FLAG_NONE);
    titleLines = std::clamp(static_cast<int>(size.y) / std::max(1, static_cast<int>(lv_font_get_line_height(titleFont))), 1, 2);
  }
  const int titleH = titleLine + (titleLines - 1) * kFontTitleLine;
  const int bodyH = lv_font_get_line_height(bodyFont);
  int bodyLines = 0;
  if (!m.body.empty()) {
    lv_point_t size;
    lv_text_get_size(&size, m.body.c_str(), bodyFont, 0, 0, 300, LV_TEXT_FLAG_NONE);
    bodyLines = std::max(1, static_cast<int>(size.y) / std::max(1, static_cast<int>(lv_font_get_line_height(bodyFont))));
  }
  const int chipH = 42;
  int blockH = kSizeIconRing + kSpaceLg + titleH;
  if (bodyLines > 0) blockH += kSpaceLg + bodyH + (bodyLines - 1) * kFontBodyLine;
  if (!m.chip.empty()) blockH += kSpaceMd + 1 + chipH;
  if (m.loadingBar) blockH += kSpaceMd + 6;
  int y = regionTop + (actionsTop - regionTop - blockH) / 2 - 3;

  const Rect ring{cx - kSizeIconRing / 2, y, kSizeIconRing, kSizeIconRing};
  box(parent, ring, m.halo ? m.halo : kColorBg, kSizeIconRing / 2, 3, m.ring);
  if (m.ringArc) {
    spinnerArc(parent, ring, *m.ringArc, 3, phaseDeg, false);
  }
  drawIcon(parent, m.icon, m.iconInk, kIconHero, cx, y + kSizeIconRing / 2);
  y += kSizeIconRing + kSpaceLg;

  text(parent, {cx - kTitleW / 2, y, kTitleW, titleH}, m.title, Text::Title, kColorTextPrimary, titleLines > 1,
       kFontTitleLine);
  y += titleH;
  if (bodyLines > 0) {
    y += kSpaceLg;
    text(parent, {cx - 150, y, 300, bodyH}, m.body, Text::Body, kColorTextSecondary, true, kFontBodyLine);
    y += bodyH + (bodyLines - 1) * kFontBodyLine;
  }
  if (!m.chip.empty()) {
    y += kSpaceMd + 1;
    const int w = textWidth(m.chip, Text::Chip) + 2 * kSpaceLg;
    box(parent, {cx - w / 2, y, w, chipH}, kColorSurface1, kSpaceMd, 1, kColorLine1);
    text(parent, {cx - w / 2, y, w, chipH}, m.chip, Text::Chip, kColorTextPrimary);
    y += chipH;
  }
  if (m.loadingBar) {
    y += kSpaceMd;
    box(parent, {cx - 80, y, 160, 6}, kColorSurface3, 3);
  }

  if (m.primary) actionButton(parent, *m.primary, true, primary, built);
  if (m.secondary) actionButton(parent, *m.secondary, false, secondary, built);
}

void toastPill(lv_obj_t* parent, Rect rect, const ToastView& toast) {
  box(parent, rect, toast.bg, kRadiusToast);
  const int textW = textWidth(toast.text, Text::Status);
  const int group = kIconToast + kSpaceXs + textW;
  const int startX = rect.x + (rect.w - group) / 2;
  const int midY = rect.y + rect.h / 2;
  drawIcon(parent, toast.icon, toast.ink, kIconToast, startX + kIconToast / 2, midY);
  leftAlign(text(parent, {startX + kIconToast + kSpaceXs, rect.y, textW + 4, rect.h}, toast.text, Text::Status,
                 toast.ink));
}

// --- remote screen -----------------------------------------------------------

struct TeamStyle {
  std::uint32_t fill;
  std::uint32_t on;
  std::uint32_t tint;
  std::uint32_t pressedGlyph;
  int badgeRadius;
  const char* letter;
};

void bar(lv_obj_t* parent, Rect r, std::uint32_t ink) { box(parent, r, ink, 1); }

void plusGlyph(lv_obj_t* parent, Rect r, std::uint32_t ink) {
  const int t = 5;
  const int cx = r.x + r.w / 2;
  const int cy = r.y + r.h / 2;
  bar(parent, {cx - kIconPlus / 2, cy - t / 2, kIconPlus, t}, ink);
  bar(parent, {cx - t / 2, cy - kIconPlus / 2, t, kIconPlus}, ink);
}

void minusGlyph(lv_obj_t* parent, Rect r, std::uint32_t ink) {
  const int t = 5;
  bar(parent, {r.x + (r.w - kIconMinus) / 2, r.y + (r.h - t) / 2, kIconMinus, t}, ink);
}

void control(lv_obj_t* parent, Rect r, bool plus, const TeamStyle& team, bool enabled, bool blocked,
             bool pressed, bool pending, int phaseDeg) {
  std::uint32_t fill;
  std::uint32_t border = 0;
  int borderW = 0;
  std::uint32_t glyph;
  lv_opa_t fillOpa = LV_OPA_COVER;
  Rect shape = r;
  if (pressed || pending) {
    fill = plus ? team.tint : kColorSurface3;
    glyph = plus ? team.pressedGlyph : kColorTextPrimary;
    // Press feedback: tint and a 0.96 scale around the centre.
    shape.w = static_cast<int>(r.w * kMotionPressScale);
    shape.h = static_cast<int>(r.h * kMotionPressScale);
    shape.x = r.x + (r.w - shape.w) / 2;
    shape.y = r.y + (r.h - shape.h) / 2;
  } else if (enabled) {
    fill = plus ? team.fill : kColorSurface2;
    glyph = plus ? team.on : kColorTextPrimary;
    borderW = plus ? 0 : kBorder;
    border = kColorLine2;
  } else if (blocked) {
    // Armed while a local attempt is in flight: dimmed, not disabled.
    fill = plus ? team.fill : kColorSurface2;
    fillOpa = plus ? 115 : LV_OPA_COVER;
    glyph = kColorTextTertiary;
  } else {
    fill = kColorSurface1;
    glyph = kColorLine1;
    borderW = kBorder;
    border = kColorSurface3;
  }
  lv_obj_t* body = box(parent, shape, fill, plus ? kRadiusPlus : kRadiusMinus, borderW, border);
  lv_obj_set_style_bg_opa(body, fillOpa, 0);
  if (pending) {
    const int d = 44;
    spinnerArc(parent, {r.x + (r.w - d) / 2, r.y + (r.h - d) / 2, d, d}, glyph, 5, phaseDeg, false, 270);
  } else if (plus) {
    plusGlyph(parent, r, glyph);
  } else {
    minusGlyph(parent, r, glyph);
  }
}

void remoteScreen(lv_obj_t* parent, const ViewModel& vm, int phaseDeg, BuiltScreen& built) {
  const RemoteView& r = vm.remote;
  statusBar(parent, vm.status, phaseDeg);

  // Tag under the status bar, replaced by the one active toast.
  if (r.toast) {
    toastPill(parent, {kSpaceXl, kSizeStatusBar - 2, kSizeToastW, kSizeToastH}, *r.toast);
  } else {
    const int w = textWidth(r.tag, Text::Micro) + 2 * kSpaceMd;
    box(parent, {kSpaceXl, kSizeStatusBar + 2, w, 24}, r.tagBg, kRadiusTile);
    text(parent, {kSpaceXl, kSizeStatusBar + 2, w, 24}, r.tag, Text::Micro, r.tagInk);
  }

  const TeamStyle teams[2] = {
      {kColorTeamAContent, kColorTeamAOn, kColorTeamATint, kColorTeamAPressedGlyph, 14, "A"},
      {kColorTeamBContent, kColorTeamBOn, kColorTeamBTint, kColorTeamBPressedGlyph, 7, "B"},
  };
  const Target plusTargets[2] = {Target::ButtonAPlus, Target::ButtonBPlus};
  const Target minusTargets[2] = {Target::ButtonAMinus, Target::ButtonBMinus};
  const std::string* names[2] = {&r.teamA, &r.teamB};
  std::vector<HitRegion> cards;

  for (int i = 0; i < 2; ++i) {
    const int bandY = kSizeStatusBar + kSizeStrip + i * (kSizeBand + kSpaceXs);
    const Rect band{kSpaceBandInset, bandY, kBandW, kSizeBand};
    box(parent, band, kColorSurface1, kRadiusBand, kBorder, teams[i].fill);
    box(parent, {band.x + kBandInner, bandY + kBandInner, kSizeBadge, kSizeBadge}, teams[i].fill,
        teams[i].badgeRadius);
    text(parent, {band.x + kBandInner, bandY + kBandInner, kSizeBadge, kSizeBadge}, teams[i].letter,
         Text::Status, teams[i].on);
    leftAlign(text(parent, {band.x + kBandInner + kSizeBadge + kSpaceSm, bandY + kBandInner, 260, kSizeBadge},
                   *names[i], Text::Team, kColorTextPrimary));

    const int rowY = bandY + kSizeBand - kBandInner - kSizeControl;
    const Rect minus{band.x + kBandInner, rowY, kSizeMinusRemoteW, kSizeControl};
    const int plusX = minus.x + minus.w + kSpaceSm;
    const Rect plus{plusX, rowY, band.x + band.w - kBandInner - plusX, kSizeControl};
    const auto state = [&](Target t, bool& pressed, bool& pending) {
      pressed = r.pressed && *r.pressed == t;
      pending = r.pending && *r.pending == t;
    };
    bool pressed = false;
    bool pending = false;
    state(minusTargets[i], pressed, pending);
    control(parent, minus, false, teams[i], r.controlsEnabled, r.controlsBlocked, pressed, pending, phaseDeg);
    built.regions.push_back({HitRegion::Kind::Remote, minusTargets[i], minus});
    state(plusTargets[i], pressed, pending);
    control(parent, plus, true, teams[i], r.controlsEnabled, r.controlsBlocked, pressed, pending, phaseDeg);
    built.regions.push_back({HitRegion::Kind::Remote, plusTargets[i], plus});
    cards.push_back({HitRegion::Kind::Remote, Target::Card, band});
  }

  // Footer.
  const int footerY = kSizeStatusBar + kSizeStrip + 2 * kSizeBand + kSpaceXs + kSpaceSm;
  if (r.footer == Footer::DimSettings) {
    const int x0 = (kScreenW - (2 * kSizeDimButtonW + kSpaceMd)) / 2;
    const Rect dim{x0, footerY, kSizeDimButtonW, kSizeDimButtonH};
    const Rect settings{x0 + kSizeDimButtonW + kSpaceMd, footerY, kSizeDimButtonW, kSizeDimButtonH};
    const struct { Rect rect; Icon icon; const std::string* label; Target target; } pills[2] = {
        {dim, Icon::Dim, &r.dimLabel, Target::DimButton},
        {settings, Icon::Settings, &r.settingsLabel, Target::SettingsButton}};
    for (const auto& pill : pills) {
      box(parent, pill.rect, kColorSurface2, kRadiusPill, 1, kColorLine1);
      const int textW = textWidth(*pill.label, Text::Button);
      const int group = kIconToast + kSpaceXs + textW;
      const int startX = pill.rect.x + (pill.rect.w - group) / 2;
      drawIcon(parent, pill.icon, kColorTextSecondary, kIconToast, startX + kIconToast / 2,
                pill.rect.y + pill.rect.h / 2);
      leftAlign(text(parent, {startX + kIconToast + kSpaceXs, pill.rect.y, textW + 4, pill.rect.h},
                     *pill.label, Text::Button, kColorTextSecondary));
      built.regions.push_back({HitRegion::Kind::Remote, pill.target, pill.rect});
    }
  } else if (r.footer == Footer::OperatorCheck && r.check) {
    const int x0 = (kScreenW - (kSizeSettingsIconW + kSpaceMd + kSizeEnableBarW)) / 2;
    const Rect settings{x0, footerY, kSizeSettingsIconW, kSizeSettingsIconH};
    const Rect confirm{x0 + kSizeSettingsIconW + kSpaceMd, footerY, kSizeEnableBarW, kSizeEnableBarH};
    box(parent, settings, kColorSurface2, kRadiusPill, 1, kColorLine1);
    drawIcon(parent, Icon::Settings, kColorTextSecondary, kIconToast, settings.x + settings.w / 2,
             settings.y + settings.h / 2);
    built.regions.push_back({HitRegion::Kind::Tap, Target::None, settings, Command::OpenSettings});
    box(parent, confirm, kColorTextPrimary, kRadiusPill);
    text(parent, confirm, r.check->label, Text::Button, kColorBg);
    built.regions.push_back({HitRegion::Kind::Primary, Target::None, confirm, r.check->command});
  } else {
    const int x0 = (kScreenW - (kSizeSettingsIconW + kSpaceMd + kSizeEnableBarW)) / 2;
    const Rect settings{x0, footerY, kSizeSettingsIconW, kSizeSettingsIconH};
    const Rect hold{x0 + kSizeSettingsIconW + kSpaceMd, footerY, kSizeEnableBarW, kSizeEnableBarH};
    box(parent, settings, kColorSurface2, kRadiusPill, 1, kColorLine1);
    drawIcon(parent, Icon::Settings, kColorTextSecondary, kIconToast, settings.x + settings.w / 2,
              settings.y + settings.h / 2);
    built.regions.push_back({HitRegion::Kind::Remote, Target::SettingsButton, settings});
    box(parent, hold, kColorBg, kRadiusPill, kBorder, kColorTextPrimary);
    if (r.holdProgressPermille > 0) {
      const int inner = (hold.w - 2 * kBorder) * r.holdProgressPermille / 1000;
      box(parent, {hold.x + kBorder, hold.y + kBorder, std::max(inner, 1), hold.h - 2 * kBorder},
          kColorSurface3, kRadiusPill - kBorder);
    }
    const int holdW = textWidth(r.holdLabel, Text::Button);
    const int group = kIconToast + kSpaceXs + holdW;
    const int startX = hold.x + (hold.w - group) / 2;
    drawIcon(parent, Icon::Lock, kColorTextPrimary, kIconToast, startX + kIconToast / 2, hold.y + hold.h / 2);
    leftAlign(text(parent, {startX + kIconToast + kSpaceXs, hold.y, holdW + 4, hold.h}, r.holdLabel, Text::Button,
                   kColorTextPrimary));
    built.regions.push_back({HitRegion::Kind::Remote, Target::UnlockBar, hold});
  }

  // Cards last: a button or footer region always wins the hit test.
  built.regions.insert(built.regions.end(), cards.begin(), cards.end());
}

// --- settings lists ------------------------------------------------------------

void ellipsis(lv_obj_t* label) { lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS); }

void listHeader(lv_obj_t* parent, const ListView& v, BuiltScreen& built) {
  const Rect back{kSpaceXl + kSpaceMd, kSpaceLg + 4, kSizeBackButton, kSizeBackButton};
  box(parent, back, kColorSurface1, kSizeBackButton / 2, 1, kColorLine1);
  drawIcon(parent, Icon::Back, kColorTextPrimary, kIconToast + 6, back.x + back.w / 2, back.y + back.h / 2);
  built.regions.push_back({HitRegion::Kind::Tap, Target::None, back, Command::Back});
  const int titleX = back.x + back.w + kSpaceMd;
  ellipsis(leftAlign2(text(parent, {titleX, back.y, kScreenW - titleX - kSpaceXl, back.h}, v.title, Text::Title,
                           kColorTextPrimary)));
}

void settingsRows(lv_obj_t* parent, const ListView& v, BuiltScreen& built) {
  constexpr int kLabelX = 68;
  constexpr int kChevronCx = 367;
  constexpr int kValueRight = 376;
  int y = kSizeListTop;
  for (const ListRow& row : v.rows) {
    const Rect rect{kSpaceXl - 2, y, kScreenW - 2 * (kSpaceXl - 2), kSizeSettingsRow};
    const int midY = y + kSizeSettingsRow / 2;
    const std::uint32_t labelInk = row.enabled ? kColorTextPrimary : kColorTextDisabled;
    drawIcon(parent, row.icon, row.enabled ? kColorTextSecondary : kColorTextDisabled, kIconRow, 44, midY);
    const int valueRight = row.chevron ? kChevronCx - kSpaceXs - kSpaceXxs : kValueRight;
    const int valueW = row.value.empty() ? 0 : std::min(textWidth(row.value, Text::Status), 190);
    ellipsis(leftAlign2(text(parent, {kLabelX, y, valueRight - valueW - kSpaceXs - kLabelX, kSizeSettingsRow},
                             row.label, Text::ButtonLg, labelInk)));
    if (valueW > 0) {
      lv_obj_t* value = text(parent, {valueRight - valueW, y, valueW + 2, kSizeSettingsRow}, row.value,
                             Text::Status, row.enabled ? kColorTextTertiary : kColorTextDisabled);
      lv_obj_set_style_text_align(value, LV_TEXT_ALIGN_RIGHT, 0);
    }
    if (row.chevron) {
      drawIcon(parent, Icon::Chevron, kColorTextSecondary, kIconStatus, kChevronCx, midY);
    }
    HitRegion region{HitRegion::Kind::Inert, Target::Other, rect};
    if (row.enabled && row.command != Command::None) {
      region = {HitRegion::Kind::Tap, Target::None, rect, row.command, row.arg};
    }
    built.regions.push_back(region);
    y += kSizeSettingsRow;
  }
}

void optionRows(lv_obj_t* parent, const ListView& v, BuiltScreen& built) {
  const bool language = v.layout == ListView::Layout::Language;
  const int rowH = language ? kSizeLangRow : kSizeOptionRow;
  const int gap = language ? kSizeLangGap : kSizeOptionGap;
  int y = kSizeListTop;
  int index = 0;
  for (const ListOption& option : v.options) {
    const Rect rect{kSpaceXl - 2, y, kScreenW - 2 * (kSpaceXl - 2), rowH};
    const int midY = y + rowH / 2;
    if (option.selected) {
      box(parent, rect, kColorSelectionBg, kRadiusToast, kBorder, kColorTextPrimary);
    } else {
      box(parent, rect, kColorSurface1, kRadiusToast, 1, kColorLine1);
    }
    drawIcon(parent, option.selected ? Icon::RadioOn : Icon::RadioOff,
             option.selected ? kColorTextPrimary : (option.enabled ? kColorLine2 : kColorLine1), 26, 48, midY);
    const std::uint32_t ink = option.enabled ? kColorTextPrimary : kColorTextDisabled;
    if (language) {
      ellipsis(leftAlign2(text(parent, {74, y + 15, 290, 30}, option.label, Text::ButtonLg, ink)));
      ellipsis(leftAlign2(text(parent, {74, y + 42, 290, 22}, option.sublabel, Text::Status, kColorTextTertiary)));
    } else {
      ellipsis(leftAlign2(text(parent, {74, y, 190, rowH}, option.label, Text::ButtonLg, ink)));
      if (!option.sublabel.empty()) {
        lv_obj_t* hint = text(parent, {206, y, 160, rowH}, option.sublabel, Text::Status, kColorTextDisabled);
        lv_obj_set_style_text_align(hint, LV_TEXT_ALIGN_RIGHT, 0);
      }
    }
    if (option.enabled) {
      built.regions.push_back({HitRegion::Kind::Tap, Target::None, rect, Command::Pick, index});
    } else {
      built.regions.push_back({HitRegion::Kind::Inert, Target::Other, rect});
    }
    y += rowH + gap;
    ++index;
  }
}

// Control mode: the read-only active-connection card, then one radio row per mode with its
// hint. Geometry follows ui-spec 4 (PreferenceRow 370 x 70, gap 8; card under the header).
void modeRows(lv_obj_t* parent, const ListView& v, BuiltScreen& built) {
  constexpr int kRowH = 70;
  constexpr int kRowGap = 8;
  constexpr int kCardGap = 10;
  constexpr int kDot = 8;
  constexpr int kValueRight = 373;
  const int x = kSpaceXl - 2;
  const int w = kScreenW - 2 * x;
  const Rect card{x, kSizeListTop, w, kSizeListRow};
  box(parent, card, kColorSurface1, kRadiusToast, 1, kColorLine1);
  const int valueW = std::min(textWidth(v.summaryValue, Text::Status), 170);
  ellipsis(leftAlign2(text(parent, {37, card.y, valueW > 0 ? kValueRight - valueW - 30 - 37 : 200, card.h},
                           v.summaryLabel, Text::Status, kColorTextSecondary)));
  lv_obj_t* value = text(parent, {kValueRight - valueW, card.y, valueW + 2, card.h}, v.summaryValue, Text::Status,
                         kColorTextPrimary);
  lv_obj_set_style_text_align(value, LV_TEXT_ALIGN_RIGHT, 0);
  box(parent, {kValueRight - valueW - kSpaceXs - kDot - 3, card.y + card.h / 2 - kDot / 2, kDot, kDot},
      kColorTextSecondary, kDot / 2);
  built.regions.push_back({HitRegion::Kind::Inert, Target::Other, card});

  int y = card.y + card.h + kCardGap;
  int index = 0;
  for (const ListOption& option : v.options) {
    const Rect rect{x, y, w, kRowH};
    if (option.selected) {
      box(parent, rect, kColorSelectionBg, kRadiusToast, kBorder, kColorTextPrimary);
    } else {
      box(parent, rect, kColorSurface1, kRadiusToast, 1, kColorLine1);
    }
    drawIcon(parent, option.selected ? Icon::RadioOn : Icon::RadioOff,
             option.selected ? kColorTextPrimary : (option.enabled ? kColorLine2 : kColorLine1), 26, 48, y + kRowH / 2);
    ellipsis(leftAlign2(text(parent, {74, y + 13, 290, 30}, option.label, Text::ButtonLg,
                             option.enabled ? kColorTextPrimary : kColorTextDisabled)));
    ellipsis(leftAlign2(text(parent, {74, y + 37, 290, 22}, option.sublabel, Text::Status,
                             option.enabled ? kColorTextTertiary : kColorTextDisabled)));
    if (option.enabled) {
      built.regions.push_back({HitRegion::Kind::Tap, Target::None, rect, Command::Pick, index});
    } else {
      built.regions.push_back({HitRegion::Kind::Inert, Target::Other, rect});
    }
    y += kRowH + kRowGap;
    ++index;
  }
}

void listScreen(lv_obj_t* parent, const ViewModel& vm, BuiltScreen& built) {
  const ListView& v = vm.list;
  listHeader(parent, v, built);
  if (v.layout == ListView::Layout::Rows) {
    settingsRows(parent, v, built);
  } else if (v.layout == ListView::Layout::Modes) {
    modeRows(parent, v, built);
  } else {
    optionRows(parent, v, built);
  }
  if (v.toast) {
    toastPill(parent, {kSpaceXl, kSizeListToastY, kSizeToastW, kSizeToastH}, *v.toast);
  }
}

// Dim: a black scrim over whatever is drawn, and the wake hint above it, undimmed.
void dimOverlay(lv_obj_t* parent, const ViewModel& vm) {
  lv_obj_t* scrim = box(parent, {0, 0, kScreenW, kScreenH}, kColorDimScrimColor, 0);
  lv_obj_set_style_bg_opa(scrim, static_cast<lv_opa_t>(kColorDimScrimOpa), 0);
  const int w = textWidth(vm.wakeHint, Text::Status) + 2 * kSpaceLg;
  const Rect pill{(kScreenW - w) / 2, kSizeWakeHintY, w, kSizeWakeHintH};
  box(parent, pill, kColorSurface2, kSizeWakeHintH / 2, 1, kColorLine1);
  text(parent, pill, vm.wakeHint, Text::Status, kColorTextPrimary);
}

}  // namespace

BuiltScreen buildScreen(lv_obj_t* parent, const ViewModel& vm, int phaseDeg) {
  lv_obj_clean(parent);
  lv_obj_set_style_bg_color(parent, theme::color(kColorBg), 0);
  lv_obj_set_style_bg_opa(parent, LV_OPA_COVER, 0);
  lv_obj_remove_flag(parent, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE));
  BuiltScreen built;
  switch (vm.kind) {
    case ViewModel::Kind::Off:
      return built;  // a black frame: no widget at all
    case ViewModel::Kind::Remote:
      remoteScreen(parent, vm, phaseDeg, built);
      break;
    case ViewModel::Kind::List:
      listScreen(parent, vm, built);
      break;
    case ViewModel::Kind::Message:
      statusBar(parent, vm.status, phaseDeg);
      messageScreen(parent, vm, phaseDeg, built);
      break;
  }
  if (vm.dimmed) {
    dimOverlay(parent, vm);
  }
  return built;
}

}  // namespace padel::ui
