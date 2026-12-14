# Padel Watch Remote — watch UI specification (final)

The complete design hand-off for the ESP32-S3 watch UI (LVGL 9, 410 × 502). It follows `docs/PRD.md` and `docs/ARCHITECTURE.md` (v1.7: Bluetooth-only, PWA over BLE HID keyboard, native iPad app over BLE GATT, Automático preference, settings schema v5). If this file and those documents disagree, the documents win: raise the difference instead of guessing. The iPad application is specified separately in `docs/PRD_iPad.md`.

## Contents

1. How to use this folder
2. Global rules
3. Main screen and behaviour
4. Control mode and connection set-up
5. Design system (tokens and components)
6. LVGL 9 hand-off
7. Copy and localization
8. Screen states (every fixture, with images)
9. Hardware assumptions to verify
10. Open points

## 1. How to use this folder

| Path                           | What it is                                                                                                                                                         |
| ------------------------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| `ui-spec.md`                   | This file.                                                                                                                                                         |
| `design-tokens.json`           | Colours, type, spacing, radii, sizes and timings. Generate `lv_color_t` / `lv_style_t` from it; never hard-code these values.                                      |
| `screens/<lang>/<fixture>.png` | One image per screen state at the panel's native 410 × 502 px, in `es` (es-ES), `en` and `pt` (pt-BR): 81 states × 3 languages.                                    |
| `reference/Watch.dc.html`      | The web prototype that produced the images. Read it to see which catalog key each label uses and how each state is built. It is **not** LVGL code: do not port it. |
| `reference/team-palette.png`   | The approved team palette supplied by the product owner.                                                                                                           |

**Fixture names are the shared IDs.** Use the same names for the simulator's fixture runner and the screenshot tests, so that `saveFailed` means the same state in the design, the simulator and CI. Compare a simulator screenshot with `screens/<lang>/<fixture>.png`.

The images were rendered from the design source in headless Chrome with the Barlow fonts. They show layout, colour and copy; the real panel (CO5300 AMOLED, rounded corners), touch and Bluetooth behaviour must still be checked at G4. The editable design canvas is the artifact “Padel Watch Remote — UI design”.

## 2. Global rules

- **Panel:** 410 × 502 px portrait, black background (`#000000`), about 315 ppi (10 px ≈ 0.8 mm). Assumed corner radius about 56 px: keep content at least 34 px from the sides in the top 48 px and the bottom 66 px.
- **Main screen never scrolls.** Settings, history and option lists may scroll.
- **All text comes from the i18n catalogs** (`src/ui/i18n/catalogs/{{es-ES,en,pt-BR}}.json`, 149 keys). No literal UI strings. Upper case (SETS, JUEGOS, strips) is styling, not stored text, except where the catalog value already is.
- **Team identity is never colour alone:** Team A = purple `#7C3AED` with a **round** `A` badge; Team B = amber `#B45309` with a **square** `B` badge. Tints `#EDE9FE` / `#FEF3C7` mark pressed and pending.
- **Status colours:** teal `#2DD4BF` synced/applied, amber `#FFB020` connecting/uncertain, coral `#FF6B5E` error/rejected/lost. Each also carries an icon and words.
- **Fonts:** Barlow Condensed 700 for scores and numbers (tabular figures); Barlow Semi Condensed 500–700 for everything else. Glyph set: Latin-1 + Latin Extended-A + `… › « » · – — ’ “ ” ¿ ¡`.
- **Team names:** one line, pixel-width ellipsis `…` at a safe grapheme boundary, never wrap, marquee or shrink. Missing name → `team.a` / `team.b`.
- **Messages (toasts):** one at a time, never over the + / − controls. On the main screen they sit in the strip under the status bar (top 46 px); on list screens at the bottom (top 436 px). They wrap to a second line rather than cut text.

## 3. Main screen and behaviour

### Main screen anatomy (synchronized)

| Area            | Size                      | Content                                                                                                                                                 |
| --------------- | ------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Status bar      | 410 × 48                  | Connection icon + label (left), battery % + outline (right).                                                                                            |
| Match strip     | 410 × 28                  | `match.set_number` left; situation tag (deuce, advantage, golden point, tie-break) or column labels `match.sets` / `match.games` right.                 |
| Team band A / B | 386 × 176 each, radius 28 | Header row: badge, name, sets tile, games tile (52 × 30). Control row: − (84 × 112), score (88 px Barlow Condensed), + (132 × 112, filled team colour). |
| Footer          | 2 pills 150 × 48          | Armed: `control.dim` + `settings.title`. Disarmed: compact Settings icon (52 × 48) + one-line hold bar `control.hold_to_unlock` (268 × 48).             |

**Remote-only (HID):** same bands with no score, no sets/games and no strip tags; a `mode.remote_only` tag sits under the status bar. Controls grow to − 128 × 112 and + 224 × 112. Minus is never disabled from local guesses.

### Behaviour that the images cannot show

**Arming and display (DISP-01–03, UI-06).**

- Dim after 60 s idle or on Atenuar: 15 % brightness, arm unchanged, `control.wake_hint` pill. The whole first touch only wakes; the next separate tap may score.
- Sleep after 300 s idle: display off and disarmed. Wake shows the disarmed screen.
- Disarmed: + / − shown disabled. The hold bar fills over 900 ms (monotonic clock). It arms **on release inside the bar** after ≥ 900 ms, never at timer expiry. Early release, sliding out, a second finger, link loss, dim/sleep or navigation cancels it.
- Opening Ajustes disarms. Returning shows the disarmed screen.

**Scoring feedback (sync).**

- Press: scale 0.96 + tint, 80 ms.
- Pending: the pressed button shows a spinner on its tint, all four controls are blocked, and the `feedback.pending` message shows.
- Applied: the changed band flashes for 1.5 s and the `feedback.applied` message shows.
- Rejected: the `NACK → error.*` message shows (ARCH §13.5) and the score is unchanged.
- No correlated answer after 2 s: `feedback.checking_status`. Still unknown after the 6 s status deadline: `feedback.uncertain`, disarm, no retry.

**Awaiting iPad confirmation (SYNC-09).** A blocking card over the bands with spinner, `feedback.waiting_confirmation`, the `confirm.*` reason and the pending action (`action.remove_team`). It has no timeout and blocks all four controls. Score unchanged until ACK.

**Game won.** A 1.2 s card shows the team and new games score (`transition` fixture).

**Ajustes › Modo de control (SYNC-06/11).**

- Three preference rows (Automático / Sincronizado / Solo mando) with their hints, under a read-only **Conexión activa** card showing the effective channel. The Ajustes row shows the saved preference.
- A native app that appears while HID is active is reported only on this screen and in Conexión.
- Picking another preference opens a confirmation: title `settings.mode_switch_confirm`, then the target name and its hint, Cancelar / Confirmar.
- With an unresolved command, the switch is refused with the `error.busy` message.
- With an uncertain command, the amber dialog appears: title `settings.mode_switch_uncertain` only, Cancelar / Confirmar.
- Then the `settings.mode_switching` screen. A failure before saving shows `settings.mode_switch_failed`, Reintentar / Cancelar, with no fallback.
- In a HID-only build, Automático and Sincronizado are disabled and show `settings.mode_unavailable`.
- Set-up flows for Automatic, native and PWA are in §4.

**Mode preference save failure.**

- Full screen with title `settings.save_failed`, body `control.locked` and **only** `common.retry`; no Cancel and no auto-dismiss.
- Retry repeats only the settings save, and is disabled while the write runs (`saveFailedSaving`).
- Success completes the switch once and returns to the disarmed main screen.
- If the verified context is lost while on this screen, Reintentar is disabled and the status bar shows the link state (`saveFailedContext`). An abandon path is still an open point (§10).

**Configuration values.**

- Each value row opens a radio list.
- Options that break a rule stay visible but disabled: dim brightness must stay below brightness, and the dim timeout must come before the sleep timeout.
- Sleep "Nunca" stays disabled until it is approved.
- A pick is saved at once. If that save fails, the `settings.save_failed` message shows and the value is kept for this session only.
- The proposed option values are listed below; they still need product confirmation.

| Setting                                        | Options (proposal)                     | Default |
| ---------------------------------------------- | -------------------------------------- | ------- |
| Brillo (`settings.brightness`)                 | 30 · 45 · 60 · 80 · 100 %              | 60 %    |
| Brillo atenuado (`settings.dim_brightness`)    | 5 · 10 · 15 · 25 · 40 %                | 15 %    |
| Tiempo hasta atenuar (`settings.dim_timeout`)  | 15 s · 30 s · 1 min · 2 min            | 1 min   |
| Tiempo hasta reposo (`settings.sleep_timeout`) | 2 · 5 · 10 · 15 min · Nunca (disabled) | 5 min   |

**Historial de sets.**

- Read-only rows in authority order: `match.set_result` plus an optional `match.tiebreak_result` line. Each row has a winner-coloured border and the winner's name.
- Fresh and empty: `match.no_history`. Stale or missing: only `sync.stale`, with the rows hidden.
- The row is hidden in remote-only mode.

## 4. Control mode and connection set-up

The watch saves a **preference** (Automático, Sincronizado or Solo mando) separately from the **effective channel** actually in use (Synchronized, Remote only or none). Automático is a selection policy, never a third scoreboard. Nothing in this section arms the watch: every route ends on the disarmed main screen, and the 900 ms hold is still required.

### Preference, effective channel, readiness and arm

| Saved preference     | Situation                             | Effective channel          | Conexión activa shows              | Watch screen                                          | Armed?                     |
| -------------------- | ------------------------------------- | -------------------------- | ---------------------------------- | ----------------------------------------------------- | -------------------------- |
| AUTOMATIC            | Cold boot, discovery running          | none                       | Sin conexión activa                | `discovering`                                         | No                         |
| AUTOMATIC            | Native validated + fresh snapshot     | Synchronized               | Sincronizado                       | main (sync), disarmed                                 | Only after the 900 ms hold |
| AUTOMATIC            | No native; HID bond usable            | none → HID after Confirmar | Solo mando                         | `nativeNotFound` → `verifyPwa` → main (HID), disarmed | Only after hold            |
| AUTOMATIC            | No native; no HID bond                | none                       | Sin conexión activa                | `nativeNotFound` → `pair` → `paired` → `verifyPwa`    | No                         |
| AUTOMATIC            | Cancel / nothing ready                | none                       | Sin conexión activa                | `noRoute`                                             | No                         |
| AUTOMATIC            | HID latched, native app appears later | HID (unchanged)            | Solo mando + App nativa disponible | main unchanged; note only in Ajustes                  | Unchanged                  |
| AUTOMATIC            | Native version / auth failure         | none                       | Sin conexión activa                | `nativeMismatch` / `nativeAuthFailed` (no HID offer)  | No                         |
| SYNCHRONIZED         | App not connected yet                 | none                       | Sin conexión activa                | `nativeSetup`                                         | No                         |
| SYNCHRONIZED         | Native validated                      | Synchronized               | Sincronizado                       | main (sync), disarmed                                 | After hold                 |
| HID                  | Bonded                                | HID after Confirmar        | Solo mando                         | `verifyPwa` → main (HID)                              | After hold                 |
| HID (HID-only build) | —                                     | HID                        | Solo mando                         | Automático and Sincronizado disabled                  | —                          |
| Any                  | Session or link lost                  | same channel only          | channel + status bar state         | `reconnect` / `stale` / `uncertain`                   | No (disarmed)              |

Rules the design enforces:

- Automático is never drawn as a scoreboard.
- HID never shows a score.
- Effective channel and preference are always shown apart.
- No screen arms the watch.

### Flows and guards

1. **Automatic start (SYNC-11).**
   - Start: `AutomaticDiscoveryStarted` → `discovering`. Allowed only at a disarmed cold boot or explicit idle set-up with no unresolved command; never mid-match.
   - Native session found: `NativeSessionValidated` (authenticated, compatible capabilities, fresh snapshot, same discovery epoch) → `nativeAuth` → main, disarmed. The saved preference is not touched.
   - No native session: `AutomaticDiscoveryExpired` → `nativeNotFound`. Usar solo mando → `verifyPwa` if bonded, else the pairing flow. Confirmar → `HidOfferAccepted` → main (HID), disarmed. Automático stays saved.
   - Cancel → `noRoute`.
2. **Manual Sincronizado.** `nativeSetup` instructions, then `nativeAuth` → main. No HID offer is ever shown.
3. **Manual Solo mando.** `pair` / `pairing` / `paired` → `verifyPwa` → main. Only iPad Settings › Bluetooth instructions are shown; native instructions are never mixed in.
4. **Changing the preference.**
   - Picking a different row opens `modeConfirm` (target name + hint). With an unresolved command, the `error.busy` message shows; with an uncertain one, the amber `modeUncertain` dialog shows.
   - The switch then runs: `switching` → target route → save. On a save failure, the full-screen `saveFailed` appears with Retry repeating only the save.
   - Switching **to Automático** resolves a verified channel (discovery, then the HID offer) before the preference is saved.
5. **Late native app.** A validated handshake while HID is latched changes nothing on the main screen. It appears only in Modo de control and Conexión.
6. **Loss.** Reconnect on the same channel only. With an unknown command outcome: reconcile, or use the existing verification dialog before any explicit switch. No fallback, no replay.

## 5. Design system

All values are in physical pixels at 410 × 502 (about 315 ppi, so 10 px ≈ 0.8 mm). The machine-readable copy is `design-tokens.json`.

### Colour

| Token                    | Value                       | Use                                                         |
| ------------------------ | --------------------------- | ----------------------------------------------------------- |
| color.bg                 | #000000                     | Screen background                                           |
| color.surface.1          | #0C0F14                     | Team band, cards                                            |
| color.surface.2          | #161B22                     | − button, list row, back button                             |
| color.surface.3          | #1E242D                     | Neutral chip, info toast, game tile                         |
| color.line.1 / .2        | #2A303A / #3A424F           | Borders; .2 for enabled −                                   |
| color.text.1 / 2 / 3     | #F2F4F7 / #AEB6C2 / #8B93A1 | Primary / body / labels (all ≥ 6:1 on black)                |
| color.text.disabled      | #5C6573                     | Disabled glyphs, losing set scores                          |
| color.teamA.content      | #7C3AED                     | A + fill, badge, band border, flash bar (white on it 5.7:1) |
| color.teamA.tint         | #EDE9FE                     | Pressed / pending fill; team text on black                  |
| color.teamB.content      | #B45309                     | B + fill, badge, band border (white on it 5.0:1)            |
| color.teamB.tint         | #FEF3C7                     | Pressed / pending fill; team text on black                  |
| color.success · bg · ink | #2DD4BF · #0D3B35 · #7FF0E0 | Synced, confirmed, paired                                   |
| color.warning · bg · ink | #FFB020 · #3D2A05 · #FFC95C | Connecting, uncertain send (never team identity)            |
| color.error · bg · ink   | #FF6B5E · #45140F · #FFB0A8 | Rejected, lost, stale, destructive                          |

### Typography

| Token        | Font · size / line                      | Glyph set       |
| ------------ | --------------------------------------- | --------------- |
| type.score   | Barlow Condensed 700 · 88 / 88, tabular | 0–9, A, D, —    |
| type.scoreSm | Barlow Condensed 700 · 64 · 32 · 22     | 0–9, –, space   |
| type.title   | Barlow Semi Condensed 700 · 28 / 32     | Latin-1 + Ext-A |
| type.team    | BSC 700 · 24 / 30 · uppercase · +0.03em | Latin-1 + Ext-A |
| type.body    | BSC 500 · 19 / 24                       | Latin-1 + Ext-A |
| type.button  | BSC 600–700 · 17 / 19 / 21              | Latin-1 + Ext-A |
| type.status  | BSC 600 · 17                            | Latin-1 + Ext-A |
| type.strip   | BSC 700 · 15 · uppercase · +0.06em      | Upper case only |
| type.micro   | BSC 600 · 14 · uppercase                | Upper case only |

### Components

| Component                    | Purpose · anatomy                                                                                                                                              | Size              | States · variants                                                                       | LVGL 9 mapping                                                                                                          | A11y · i18n                                 |
| ---------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------- | ----------------- | --------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------- | ------------------------------------------- |
| AppShell                     | Root screen; status bar + content slot + overlay layer                                                                                                         | 410×502           | main, message, list                                                                     | lv_screen + lv_layer_top() for overlays                                                                                 | —                                           |
| StatusBar                    | Connection indicator left, battery right                                                                                                                       | 410×48, pad 16/38 | hidden on list screens                                                                  | lv_obj, flex row, space-between                                                                                         | Text beside every icon                      |
| ConnectionIndicator          | Icon + label                                                                                                                                                   | auto×18           | synced · bluetooth · connecting · reconnecting · disconnected · unavailable             | lv_image (A8) or symbol font + lv_label; arc for spinner                                                                | Label ≤ 16 chars                            |
| BatteryIndicator             | % text + 27×14 outline with fill                                                                                                                               | ~70×18            | normal · low ≤ 15%                                                                      | lv_label + lv_bar (range 0–100)                                                                                         | Colour + number                             |
| TeamScoreCard                | Band: header row + control row                                                                                                                                 | 386×176           | idle · flash · stale · disabled                                                         | lv_obj flex column, border styled per team                                                                              | Letter + badge shape + name                 |
| TeamControlCard              | Remote variant of the band, no score                                                                                                                           | 386×176           | idle · sent · disabled                                                                  | Same class, score hidden (LV_OBJ_FLAG_HIDDEN)                                                                           | As above                                    |
| ScoreDisplay                 | Point value + 44×4 flash bar                                                                                                                                   | flex×112          | 0 · 15 · 30 · 40 · AD · TB digits · —                                                   | lv_label, 88 px font; lv_obj bar                                                                                        | Never localized                             |
| IncrementButton              | Filled team colour, + glyph 52                                                                                                                                 | 132×112           | default · pressed · pending · dimmed · disabled                                         | lv_button + lv_label (symbol font)                                                                                      | action.add_team (“Añadir punto a Pareja A”) |
| DecrementButton              | Outline on surface.2, − glyph 40                                                                                                                               | 84×112            | default · pressed · pending · dimmed · disabled                                         | lv_button + lv_label                                                                                                    | action.remove_team                          |
| MatchSummary                 | State strip + column labels                                                                                                                                    | 410×28            | set · deuce · advantage (team) · golden · tie-break · super tie-break · stale · remote  | lv_obj row + lv_label pill                                                                                              | ≤ 25 chars upper case                       |
| GameIndicator · SetIndicator | Number tiles in band header                                                                                                                                    | 52×30 each        | value · stale “—”                                                                       | lv_label with bg + radius 8                                                                                             | Column labels above                         |
| IconButton                   | Round back button                                                                                                                                              | 52×52             | default · pressed                                                                       | lv_button + symbol                                                                                                      | Hidden label “Atrás”                        |
| LockControl                  | One-line hold-to-unlock bar in the footer, with fill; arms on release inside after ≥ 900 ms (fixed)                                                            | 268×48            | idle · holding · done                                                                   | lv_button + child lv_bar animated by lv_anim over 900 ms                                                                | Text says “Mantén”                          |
| SettingsItem                 | Icon · label · value · chevron                                                                                                                                 | 370×56            | default · pressed · unavailable                                                         | lv_list_add_button or custom row                                                                                        | Value right, ellipsis label                 |
| LanguageSelector             | Radio rows, native names + locale                                                                                                                              | 370×76            | selected · unselected                                                                   | lv_obj rows, LV_STATE_CHECKED                                                                                           | Names never translated                      |
| ConfirmationDialog           | Title, optional body, Cancel / confirm — forget device (coral), mode switch (white), uncertain-command check (amber, title only)                               | 370×auto          | open · sending                                                                          | lv_msgbox or custom on lv_layer_top, scrim 82%                                                                          | Cancel on the left                          |
| WaitingConfirmationCard      | Blocking card: spinner ring, feedback.waiting_confirmation, confirm.* reason, pending action                                                                   | 366×auto          | awaiting · resolving                                                                    | lv_obj on layer_top, scrim 66%; no timer                                                                                | Team-coloured border + words                |
| DimControl · WakeOverlay     | Footer Atenuar button; full-screen overlay that eats the whole wake gesture                                                                                    | 150×48 · 410×502  | bright · dimmed (hint) · asleep (off)                                                   | lv_button; overlay obj with LV_OBJ_FLAG_CLICKABLE on layer_top                                                          | control.wake_hint                           |
| SetHistoryView               | Read-only list of setHistory: set result, tie-break line, winner                                                                                               | 370×58–70         | standard · tie-break · match tie-break · empty                                          | ListScreen preset                                                                                                       | match.set_result / tiebreak_result          |
| ModeSelector                 | Ajustes › Modo de control: three radio rows (settings.mode_automatic / _synchronized / _remote_only) with their hints, under an EffectiveConnectionCard        | 370×70 per row    | selected · available · unavailable (HID-only: Automático + Sincronizado) · busy refusal | ListScreen preset, LV_STATE_CHECKED; never bound directly to transport; saves preference only after a successful switch | Check + text, not colour alone              |
| EffectiveConnectionCard      | Read-only card: settings.mode_effective + effective channel (Sincronizado · Solo mando · Sin conexión activa); optional second row connection.native_available | 370×56 (+46)      | sync (teal dot) · remote (grey dot) · none (coral dot) · late native (amber row)        | lv_obj card, two lv_label per row; not clickable                                                                        | Words + dot; never looks like a choice      |
| SetupScreen (v1.7)           | ConnectionScreen presets for discovery, native set-up, authenticating, not found, PWA check, no route, mismatch, auth failed                                   | 410×454           | 8 presets                                                                               | Same ConnectionScreen component, data-driven; device name chip is data                                                  | No countdown shown for discovery            |
| OptionSelector               | Ajustes value lists (brillo, brillo atenuado, tiempo hasta atenuar / reposo): radio rows, value via settings.percent / seconds / minutes / never               | 370×60            | selected · available · disabled (rule or not approved)                                  | ListScreen preset, LV_STATE_CHECKED / LV_STATE_DISABLED; save on pick through ISettingsStore                            | Check + text; disabled rows stay visible    |
| SaveFailedScreen             | Full-screen mode-preference save failure: coral ring, settings.save_failed, control.locked, one Reintentar button                                              | 410×502           | failed · saving (Retry disabled, spinner ring)                                          | ConnectionScreen preset; button dispatches ModeSwitchSaveRetryRequested only                                            | No Cancel, no auto-dismiss (ARCH §10.5)     |
| ConnectionScreen             | Message layout: ring, title, body, ≤ 2 actions                                                                                                                 | 410×454           | 9 connection states                                                                     | Flex column; lv_arc for spinner ring                                                                                    | Body ≤ 4 lines in pt-BR                     |
| TransientFeedback            | Toast over the strip                                                                                                                                           | 366×32            | info · ok · warn · error                                                                | lv_obj on layer_top + lv_timer to hide                                                                                  | Icon + words; one at a time                 |
| ErrorState · EmptyState      | ConnectionScreen presets (hwfail, no match)                                                                                                                    | 410×454           | —                                                                                       | Same component, data-driven                                                                                             | Error codes not localized                   |
| MatchFinishedView            | Banner, winner, set table, correction buttons                                                                                                                  | 410×454           | sync only                                                                               | Flex column, lv_table or label grid                                                                                     | Tie-break shown as superscript              |

### Spacing, targets and motion

- **Spacing · radius:** space: 4 · 8 · 10 · 12 · 16 · 22 · 26 · 38 screen inset: 12 sides of bands, 38 status bar radius: 56 screen · 28 band · 26 + · 22 − · 24 pill · 16 toast · 8 tile
- **Targets · icons:** + 132×112 (sync), 224×112 (remote) − 84×112 (sync), 128×112 (remote) primary action 300×64 · secondary 140×48 min icons: 52 + · 40 − · 44 hero · 22 row · 18 status
- **Motion:** press 80 ms (scale 0.96 + tint fill) · initial response 2000 ms · status-response 6 s · heartbeat 2 s, stale after 6 s · dim after 60 s (15%) · sleep after 300 s · toast 1500 ms (sent 1800) · band flash 1500 ms · game card 1200 ms · hold-to-unlock 900 ms · spinner arc 1000 ms/turn. Nothing loops except a visible spinner.

## 6. LVGL 9 hand-off

One UI library builds for both the SDL2 simulator (410 × 502 window) and the ESP32-S3. The UI reads a view model and emits semantic commands; it never knows the transport or scoring rules.

### Component hierarchy

```text
ui::App
├─ MatchScreen            lv_screen, flex column
│  ├─ StatusBar           h48  row · space-between
│  ├─ MatchSummary        h28  row
│  ├─ TeamBand[A]         h176 column · gap 8
│  │  ├─ Header           h30  row: Badge · Name(flex 1) · Sets · Games
│  │  └─ Controls         h112 row · gap 10
│  │     ├─ DecrementButton  w84  (w128 remote)
│  │     ├─ ScoreDisplay     flex 1 (hidden remote)
│  │     └─ IncrementButton  w132 (flex 1 remote)
│  ├─ TeamBand[B]         same class
│  └─ BottomBar           Dim · Settings | Settings · HoldToUnlock
├─ MessageScreen          ring · title · body · actions
├─ FinishedScreen
├─ ListScreen             settings · mode · language · connection · history
└─ lv_layer_top()         Toast · GameCard · WaitingCard · Dialog · WakeOverlay
```

### View model and commands

```text
struct MatchView {          // sync v3 SNAPSHOT only
  uint64_t revision; Status status;   // ACTIVE, FINISHED, NO_ACTIVE_MATCH
  optional<uint8_t> set_no;
  optional<string> name[2];         // null → team.a / team.b
  PointToken pts[2];                // 0 15 30 40 AD, TB digits
  uint8_t games[2], sets[2];
  Situation situation;              // REGULAR DEUCE ADVANTAGE GOLDEN_POINT TIE_BREAK
  optional<Team> adv_team; optional<TbType> tb_type;
  SetSummary history[16];
  ActionSet allowed;
};
enum class Cmd { ADD_POINT_A, REMOVE_POINT_A,
                 ADD_POINT_B, REMOVE_POINT_B };
struct UiState {   // mirrors RemoteState (ARCH 5.1)
  Preference pref;           // Automatic, Synchronized, RemoteOnly (saved, settings v5)
  Mode mode;                 // effective: None, Synced, RemoteOnly
  Link link;                 // Synced, Bluetooth, Connecting,
                             // Reconnecting, Disconnected, Unavailable
  bool armed;
  DisplayState display;      // Bright, Dimmed, Asleep
  CommandState cmd;          // Idle, Processing, AwaitingConfirmation, Resolving, Uncertain
  optional<MatchView> view;  // empty = stale or remote
};
```

### Events and callbacks

| Control            | LVGL event                                                              | Guard                                                                                                                                      | Result                                                                                                                                                                                                                                   |
| ------------------ | ----------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------ | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| + / − (4 buttons)  | LV_EVENT_CLICKED only                                                   | armed, not locked, no pending, link usable, phase Playing (− also allowed when Finished)                                                   | emit Cmd with a fresh command id; set pending; start 2000 ms command timeout (ARCH 13.4)                                                                                                                                                 |
| − in any game      | LV_EVENT_CLICKED                                                        | REMOVE_POINT_x in snapshot allowedActions (sync); always enabled in HID                                                                    | single tap, no watch dialog; engine replays (ARCH 7.4)                                                                                                                                                                                   |
| Press feedback     | LV_EVENT_PRESSED / PRESS_LOST                                           | —                                                                                                                                          | LV_STATE_PRESSED style: scale 0.96, brighter border. PRESS_LOST cancels                                                                                                                                                                  |
| Long press         | LV_EVENT_LONG_PRESSED(_REPEAT)                                          | ignored on scoring buttons                                                                                                                 | no repeat, no extra command                                                                                                                                                                                                              |
| Second finger      | indev read                                                              | FT3168 driver reports first point only while a press is active                                                                             | no ambiguous commands                                                                                                                                                                                                                    |
| Wake from sleep    | indev + display power                                                   | dimmed: first touch only restores brightness, stays armed; asleep: first touch wakes disarmed                                              | wake never scores; no command from the overlay touch                                                                                                                                                                                     |
| LockControl        | PRESSED starts fill (track pointer); RELEASED inside                    | elapsed ≥ 900 ms (kUnlockHoldMs) and guards still valid; PRESS_LOST, second pointer, dim/sleep or link loss cancel                         | arm on release, never at timer expiry; no score                                                                                                                                                                                          |
| Control mode       | LV_EVENT_CLICKED on a radio row                                         | different, available mode; no unresolved command (else error.busy); uncertain command → verification dialog (title only, Cancel / Confirm) | confirm → RequestModeChange(target): disarm, switching screen; fence old channel, verify new, save preferredMode (settings v5), then ModeSwitchCompleted = disarmed main. Fencing or save failure = ModeSwitchFailed, retry, no fallback |
| Save Retry         | LV_EVENT_CLICKED on Reintentar                                          | SaveFailed state, same attempt and verified context, no write in flight                                                                    | ModeSwitchSaveRetryRequested: one atomic save of the same target, button disabled until it ends; failure = same screen; success = ModeSwitchCompleted, disarmed main                                                                     |
| Settings value     | LV_EVENT_CLICKED on an option row                                       | option enabled (dim < bright, dim timeout < sleep timeout)                                                                                 | update in RAM, refresh, save; failure = settings.save_failed message, value kept for this session only                                                                                                                                   |
| Automatic set-up   | AutomaticDiscoveryStarted (cold boot, Reintentar, switch to Automático) | pref AUTOMATIC, disarmed, no unresolved command, current epoch                                                                             | discovering screen; advertise only; nothing armed                                                                                                                                                                                        |
| Native ready       | NativeSessionValidated                                                  | authenticated, compatible capabilities, fresh snapshot, same discovery epoch                                                               | effective = Synchronized; main screen disarmed; saved preference unchanged                                                                                                                                                               |
| Discovery ends     | AutomaticDiscoveryExpired                                               | no validated native session in the window                                                                                                  | nativeNotFound: Usar solo mando / Reintentar                                                                                                                                                                                             |
| Accept HID         | HidOfferAccepted (Confirmar on verifyPwa)                               | bonded, usable HID link; operator checked PWA + scoreboard                                                                                 | effective = Remote only; main disarmed; Automático stays saved                                                                                                                                                                           |
| Late native        | NativeSessionValidated while HID is effective                           | effective already latched                                                                                                                  | no route change; show native_available in Modo de control and Conexión only                                                                                                                                                              |
| Session lost       | NativeSessionInvalidated / BlePermissionChanged                         | current session                                                                                                                            | disarm, stale score, reconcile; same channel only                                                                                                                                                                                        |
| Ack / state update | lv_async_call from transport task                                       | match_id equals current; command id equals pending                                                                                         | clear pending, flash band, toast; update labels only if changed                                                                                                                                                                          |
| Ack timeout        | lv_timer 2000 ms, then 6 s status deadline                              | no correlated ACK or COMMAND_STATUS                                                                                                        | STATUS_REQUEST (Comprobando estado…); still unknown → Comprueba el marcador + disarm; never retry. AWAITING_CONFIRMATION stops the 2 s timer.                                                                                            |

### Simulator fixtures and acceptance criteria

| Fixture ids (Watch component)                                                                                                                     | Mock input                                                               | Pass when                                                                                                                 |
| ------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------ | ------------------------------------------------------------------------------------------------------------------------- |
| initial, p1530                                                                                                                                    | MatchView snapshots                                                      | Scores, games, sets match the snapshot; nothing drawn before the first snapshot arrives                                   |
| deuce, adv, golden, tiebreak, mtb, names                                                                                                          | scoring.situation, advantageTeam, tieBreakType; 64-codepoint names       | Strip text matches tag in all 3 locales; two-digit TB score inside the 126 px slot                                        |
| pending, accepted, rejected                                                                                                                       | Mock ack delay 450 ms; NACK flag; lost-ACK flag                          | Second tap during pending sends nothing; score changes only after ack; rejection leaves score unchanged                   |
| correction, waiting, declined                                                                                                                     | REMOVE_POINT_B within and across a game; engine-confirmation case        | One tap; waiting card stays with no timeout until ACK or NACK; decline leaves score unchanged                             |
| stale, reconnect, lost, rearm                                                                                                                     | Drop link for 5 s, restore                                               | Scores become “—” within 1 frame of link loss; controls disabled; after restore, controls stay off until held 900 ms      |
| remote, remoteSent, remoteOff                                                                                                                     | BLE HID connected / dropped                                              | No score, games or sets ever drawn; feedback says “Comando enviado”, never “confirmado”                                   |
| finished, nomatch                                                                                                                                 | phase Finished / NoMatch                                                 | + hidden; − sends directly when allowedActions permit; no local match creation                                            |
| dimmed, asleep, lock                                                                                                                              | Fake clock 60 s / 300 s; tap during dim; tap at timer boundary           | Dimmed stays armed and the first full touch emits nothing; asleep wakes disarmed; one serialized decision at the boundary |
| settings*, history*, language, about, brightness, dimBrightness, dimTimeout, sleepTimeout, mode*, switching, switchFailed, saveFailed*            | locale es / en / pt                                                      | No text clipped or overlapping at 410×502; language persists across reboot, offline                                       |
| modeAuto*, modeRemote, modeLateNative, discovering, nativeAuth, nativeNotFound, verifyPwa, noRoute, nativeSetup, nativeMismatch, nativeAuthFailed | prefs × effective channel; native present / HID bond / late native flags | Saved preference and effective channel always shown separately; no screen arms; late native never switches                |
| startup … pairtimeout                                                                                                                             | Mock pairing outcomes                                                    | Each outcome has exactly one way forward and one way back                                                                 |

### Implementation notes

- **Styles and theme:** Create every lv_style_t once at boot from the tokens: base, band, bandA, bandB, plus, plusA, plusB, minus, pill, toast[4]. Team variants differ only in colours. Use LV_STATE_PRESSED, LV_STATE_DISABLED and LV_STATE_CHECKED selectors instead of swapping styles in callbacks. Disable the default theme’s transitions.
- **Fonts and icons:** lv_font_conv, 4 bpp. Score 88 px: digits, A, D, em dash only (~25 KB). Text faces 14–28 px: U+0020–007E, U+00A0–00FF, U+0100–017F, plus “ › « » … · – — ’ “ ”. Icons as a small symbol font (stroke glyphs above) so they tint with text colour. Estimated total under 400 KB flash.
- **Performance and memory:** RGB565 framebuffer 410×502×2 ≈ 403 KB: two partial buffers (1/10 screen) in internal RAM with DMA, or one full buffer in PSRAM if tearing is acceptable. Point changes only invalidate score labels. No opacity on large areas, no shadows, no gradients. Toasts and cards sit on layer_top to avoid relayout of the bands.
- **Layout:** Flex everywhere except the language list and finished table; no absolute positions inside bands. Bands use fixed heights (176) so text changes never move buttons. Grid only where columns must align (set/game tiles with their labels).
- **Animation limits:** Only: press scale (80 ms), hold fill (900 ms), spinner arc while waiting, toast and card show/hide (150 ms). All via lv_anim on a single property. No animation runs while idle on the match screen.
- **Strings:** The 149-key es-ES / en / pt-BR catalogs, compiled in; no extra keys. Missing keys fall back to es-ES. Labels use LV_LABEL_LONG_DOT where they can truncate (team names) and LV_LABEL_LONG_WRAP for bodies.

### Control mode and set-up screens: component tree and events

```
ControlModeScreen (ListScreen preset, scrollable)
├─ Header             h52  back IconButton 52×52 + title type.title (28/32)
├─ EffectiveConnectionCard  w370, radius 20, bg surface.1, border 1.5 surface.3, pad 4×16
│   ├─ Row  min-h 46: label (BSC 500 18, text.2) · dot 8 + value (BSC 700 18, status colour)
│   └─ Row? (only when lateNative)  label native_available (warning ink #FFC95C) · amber dot
└─ PreferenceRow ×3   w370 h70 radius 20, gap 8; radio 26 (ring 2.5) + label (BSC 600 22) + hint (BSC 500 15, text.3)
      selected: bg #1C1530, border 2 #F2F4F7 · disabled: ink #5C6573, ring #2A303A, hint = settings.mode_unavailable
SetupScreen (ConnectionScreen preset, 410×454 under the 48 px status bar)
├─ Ring 88 (border 3; top arc = state colour; halo when error/warn) + icon 44
├─ Title type.title (28/32, wraps ≤ 3 lines) · Body BSC 500 19/24 text.2
├─ DeviceChip (optional): Barlow Condensed 700 26, bg surface.2, radius 12 — data, not translated
└─ Actions: Primary 300×64 radius 32 (white) · Secondary 300×48 outline
```

Colours:

- discovery and authenticating rings: top arc amber `#FFB020` or teal `#2DD4BF`;
- not found: amber ring with halo `#2A1D04`;
- no route, mismatch and auth failure: coral `#FF6B5E` with halo `#2A0D0A`.

Icons are new 24-unit stroke paths, `tablet` (native app) and `keys` (keyboard / PWA); `key`, `off` and `x` are reused.

| Watch control / screen                                                  | LVGL event                 | Reducer event                                                       | Visible / enabled when                                                    |
| ----------------------------------------------------------------------- | -------------------------- | ------------------------------------------------------------------- | ------------------------------------------------------------------------- |
| Cold boot / Reintentar on `noRoute`, `nativeNotFound`, `nativeMismatch` | timer / `LV_EVENT_CLICKED` | `AutomaticDiscoveryStarted`                                         | pref AUTOMATIC, disarmed, no unresolved command                           |
| (transport)                                                             | —                          | `NativeSessionValidated`                                            | authenticated + capabilities + fresh snapshot, same epoch → main disarmed |
| (timer)                                                                 | —                          | `AutomaticDiscoveryExpired`                                         | no validated session → `nativeNotFound`                                   |
| Usar solo mando                                                         | `LV_EVENT_CLICKED`         | (navigation)                                                        | → `verifyPwa` if bonded, else `pair`                                      |
| Confirmar on `verifyPwa`                                                | `LV_EVENT_CLICKED`         | `HidOfferAccepted`                                                  | usable bonded HID link → effective HID, disarmed                          |
| Cancelar on `discovering` / `verifyPwa`                                 | `LV_EVENT_CLICKED`         | (navigation)                                                        | → `noRoute`                                                               |
| Preference row                                                          | `LV_EVENT_CLICKED`         | opens confirmation → `RequestModeChange(targetPreference)`          | different and available; busy → `error.busy`; uncertain → `modeUncertain` |
| Dialog Confirmar / Cancelar                                             | `LV_EVENT_CLICKED`         | `ModeSwitchVerificationConfirmed` / `…Cancelled` (uncertain dialog) | see Control mode row above                                                |
| Reintentar on `saveFailed`                                              | `LV_EVENT_CLICKED`         | `ModeSwitchSaveRetryRequested`                                      | disabled while writing **or while the context is invalid**                |
| (transport)                                                             | —                          | `NativeSessionInvalidated`, `BlePermissionChanged`                  | disarm, stale score, same channel only                                    |

Fixtures for these screens (same names in the canvas, the PNGs and the simulator):

- Watch: `modeAutoSync`, `modeAutoHid`, `modeAutoNone`, `modeRemote`, `modeHidOnly`, `modeLateNative`, `modeConfirmAuto`, `settingsAuto`, `connsetLateNative`, `discovering`, `nativeSetup`, `nativeAuth`, `nativeNotFound`, `verifyPwa`, `noRoute`, `nativeMismatch`, `nativeAuthFailed`, `saveFailedContext`.

The prototype has switches for _Cold boot · Automatic_, _Native app present_, _HID bond present_ and _Native app arrives late_.

## 7. Copy and localization

- All text comes from `src/ui/i18n/catalogs/{es-ES,en,pt-BR}.json` (149 keys each, identical keys and placeholders). Spanish is the default and fallback.
- `connection.bluetooth_off`, `connection.permission_denied`, `connection.select_watch` and `connection.no_watch_found` are iPad-side states and are not used on the watch.
- Every phrase on every screen was checked at 410 × 502 in all three languages. Messages wrap to two lines rather than being cut.
- Proposed rewording, not yet in the catalogs: `connection.switch_required` (“Cambia el modo en Ajustes”) is shown inside Ajustes. Proposal: “Cámbialo en Modo de control” / “Change it in Control mode” / “Altere em Modo de controle”.

## 8. Screen states

### Scoreboard: synchronized (native app)

All values come from the v3 snapshot (SYNC-08): set number, names or A/B fallback, points, games, sets, situation tag, history and allowedActions. Text comes from the supplied catalogs. Each frame is a fixture id of the Watch component.

| Fixture      | Screen                     | What it shows / rules                             | Image                                                                                               |
| ------------ | -------------------------- | ------------------------------------------------- | --------------------------------------------------------------------------------------------------- |
| `p1530`      | Armed · set 2, 15–30       | prototype state; footer Atenuar + Ajustes (UI-05) | [es](screens/es/p1530.png) · [en](screens/en/p1530.png) · [pt](screens/pt/p1530.png)                |
| `names`      | Authoritative team names   | 64-codepoint names truncate; badge keeps A/B      | [es](screens/es/names.png) · [en](screens/en/names.png) · [pt](screens/pt/names.png)                |
| `initial`    | Confirmed 0–0              | − disabled by allowedActions (SYNC-07)            | [es](screens/es/initial.png) · [en](screens/en/initial.png) · [pt](screens/pt/initial.png)          |
| `deuce`      | Deuce                      | match.deuce from scoring.situation                | [es](screens/es/deuce.png) · [en](screens/en/deuce.png) · [pt](screens/pt/deuce.png)                |
| `adv`        | Advantage                  | match.advantage_team; AD → match.advantage_short  | [es](screens/es/adv.png) · [en](screens/en/adv.png) · [pt](screens/pt/adv.png)                      |
| `golden`     | Golden point               | neutral tag, never team colour                    | [es](screens/es/golden.png) · [en](screens/en/golden.png) · [pt](screens/pt/golden.png)             |
| `tiebreak`   | Set tie-break              | TIE_BREAK / SET, two-digit points                 | [es](screens/es/tiebreak.png) · [en](screens/en/tiebreak.png) · [pt](screens/pt/tiebreak.png)       |
| `mtb`        | Match tie-break            | TIE_BREAK / MATCH → super tie-break               | [es](screens/es/mtb.png) · [en](screens/en/mtb.png) · [pt](screens/pt/mtb.png)                      |
| `pending`    | Processing                 | feedback.pending, all four inert                  | [es](screens/es/pending.png) · [en](screens/en/pending.png) · [pt](screens/pt/pending.png)          |
| `accepted`   | Applied                    | ACK + reconciled snapshot → feedback.applied      | [es](screens/es/accepted.png) · [en](screens/en/accepted.png) · [pt](screens/pt/accepted.png)       |
| `correction` | Team-specific removal      | one tap; snapshot replaces state                  | [es](screens/es/correction.png) · [en](screens/en/correction.png) · [pt](screens/pt/correction.png) |
| `waiting`    | Awaiting iPad confirmation | blocking card, no timeout (SYNC-09)               | [es](screens/es/waiting.png) · [en](screens/en/waiting.png) · [pt](screens/pt/waiting.png)          |
| `declined`   | Confirmation declined      | NACK CONFIRMATION_DECLINED, no mutation           | [es](screens/es/declined.png) · [en](screens/en/declined.png) · [pt](screens/pt/declined.png)       |
| `rejected`   | Rejected                   | NACK NOT_ALLOWED → error.not_allowed              | [es](screens/es/rejected.png) · [en](screens/en/rejected.png) · [pt](screens/pt/rejected.png)       |
| `checking`   | Checking status            | lost response → STATUS_REQUEST                    | [es](screens/es/checking.png) · [en](screens/en/checking.png) · [pt](screens/pt/checking.png)       |
| `uncertain`  | Unknown outcome            | feedback.uncertain, disarmed, no retry            | [es](screens/es/uncertain.png) · [en](screens/en/uncertain.png) · [pt](screens/pt/uncertain.png)    |
| `transition` | Game won                   | 1.2 s card from snapshot                          | [es](screens/es/transition.png) · [en](screens/en/transition.png) · [pt](screens/pt/transition.png) |
| `stale`      | Stale snapshot             | scores hidden, controls blocked                   | [es](screens/es/stale.png) · [en](screens/en/stale.png) · [pt](screens/pt/stale.png)                |
| `nomatch`    | No active match            | NO_ACTIVE_MATCH, no score                         | [es](screens/es/nomatch.png) · [en](screens/en/nomatch.png) · [pt](screens/pt/nomatch.png)          |
| `finished`   | Match finished             | final result; − only if allowedActions            | [es](screens/es/finished.png) · [en](screens/en/finished.png) · [pt](screens/pt/finished.png)       |
| `lowbat`     | Low battery                | ≤ 15% reliable telemetry                          | [es](screens/es/lowbat.png) · [en](screens/en/lowbat.png) · [pt](screens/pt/lowbat.png)             |
| `nobattery`  | Battery unavailable        | “—”, never an invented level                      | [es](screens/es/nobattery.png) · [en](screens/en/nobattery.png) · [pt](screens/pt/nobattery.png)    |

### Scoreboard: remote only (PWA keyboard)

No score, games, sets, tags or +1 (UI-01). Both − stay enabled when armed; the iPad decides. Same footer and dim behaviour as synchronized mode.

| Fixture         | Screen              | What it shows / rules          | Image                                                                                                        |
| --------------- | ------------------- | ------------------------------ | ------------------------------------------------------------------------------------------------------------ |
| `remoteLocked`  | Connected, disarmed | Bluetooth ≠ app ready          | [es](screens/es/remoteLocked.png) · [en](screens/en/remoteLocked.png) · [pt](screens/pt/remoteLocked.png)    |
| `remote`        | Armed               | larger targets                 | [es](screens/es/remote.png) · [en](screens/en/remote.png) · [pt](screens/pt/remote.png)                      |
| `remoteSent`    | Command sent        | local submission only          | [es](screens/es/remoteSent.png) · [en](screens/en/remoteSent.png) · [pt](screens/pt/remoteSent.png)          |
| `remoteBusy`    | Busy                | feedback.busy during down/up   | [es](screens/es/remoteBusy.png) · [en](screens/en/remoteBusy.png) · [pt](screens/pt/remoteBusy.png)          |
| `remoteNotSent` | Not sent            | disarmed                       | [es](screens/es/remoteNotSent.png) · [en](screens/en/remoteNotSent.png) · [pt](screens/pt/remoteNotSent.png) |
| `remoteOff`     | Bluetooth lost      | nothing can be sent            | [es](screens/es/remoteOff.png) · [en](screens/en/remoteOff.png) · [pt](screens/pt/remoteOff.png)             |
| `remoteDimmed`  | Dimmed              | still armed; first touch wakes | [es](screens/es/remoteDimmed.png) · [en](screens/en/remoteDimmed.png) · [pt](screens/pt/remoteDimmed.png)    |

### Startup, pairing and session

The device name is data (Padel Remote-XXXX, example suffix). The session-code screen uses connection.session_code_*; its direction is decided at G0.

| Fixture       | Screen                 | What it shows / rules                        | Image                                                                                                  |
| ------------- | ---------------------- | -------------------------------------------- | ------------------------------------------------------------------------------------------------------ |
| `startup`     | Startup                | startup.loading                              | [es](screens/es/startup.png) · [en](screens/en/startup.png) · [pt](screens/pt/startup.png)             |
| `hwfail`      | Startup failed         | startup.failed + startup.hardware_error_code | [es](screens/es/hwfail.png) · [en](screens/en/hwfail.png) · [pt](screens/pt/hwfail.png)                |
| `pair`        | Not paired             | connection.pair + pairing_instructions       | [es](screens/es/pair.png) · [en](screens/en/pair.png) · [pt](screens/pt/pair.png)                      |
| `pairing`     | Pairing window (120 s) | cancel returns                               | [es](screens/es/pairing.png) · [en](screens/en/pairing.png) · [pt](screens/pt/pairing.png)             |
| `paired`      | Paired                 | connection.pairing_success                   | [es](screens/es/paired.png) · [en](screens/en/paired.png) · [pt](screens/pt/paired.png)                |
| `pairfail`    | Pairing failed         | forget_ipad hint                             | [es](screens/es/pairfail.png) · [en](screens/en/pairfail.png) · [pt](screens/pt/pairfail.png)          |
| `pairtimeout` | Pairing timed out      | pairtimeout                                  | [es](screens/es/pairtimeout.png) · [en](screens/en/pairtimeout.png) · [pt](screens/pt/pairtimeout.png) |
| `session`     | Sync session code      | watch shows code, iPad enters it (G0)        | [es](screens/es/session.png) · [en](screens/en/session.png) · [pt](screens/pt/session.png)             |
| `reconnect`   | Reconnecting           | controls locked                              | [es](screens/es/reconnect.png) · [en](screens/en/reconnect.png) · [pt](screens/pt/reconnect.png)       |
| `lost`        | Connection error       | no queue, no replay                          | [es](screens/es/lost.png) · [en](screens/en/lost.png) · [pt](screens/pt/lost.png)                      |

### Connection set-up: Automatic, native app and PWA

Everything here happens disarmed. Automatic looks for a validated native session first (proposed 10 s, no countdown on screen), then offers Remote only with an explicit check of the PWA and the scoreboard. Native and PWA instructions are never mixed. After any route is ready the watch returns to the main screen disarmed; the 900 ms hold is still required.

| Fixture            | Screen                          | What it shows / rules                                                   | Image                                                                                                                 |
| ------------------ | ------------------------------- | ----------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------- |
| `discovering`      | Automatic: looking              | watch advertises; it does not scan for apps · AutomaticDiscoveryStarted | [es](screens/es/discovering.png) · [en](screens/en/discovering.png) · [pt](screens/pt/discovering.png)                |
| `nativeAuth`       | Native found: authenticating    | NativeSessionValidated after auth + fresh snapshot                      | [es](screens/es/nativeAuth.png) · [en](screens/en/nativeAuth.png) · [pt](screens/pt/nativeAuth.png)                   |
| `nativeNotFound`   | Native not found                | AutomaticDiscoveryExpired; Usar solo mando / Reintentar                 | [es](screens/es/nativeNotFound.png) · [en](screens/en/nativeNotFound.png) · [pt](screens/pt/nativeNotFound.png)       |
| `verifyPwa`        | Check the PWA (HID bond exists) | keyboard link only; Confirmar = HidOfferAccepted                        | [es](screens/es/verifyPwa.png) · [en](screens/en/verifyPwa.png) · [pt](screens/pt/verifyPwa.png)                      |
| `noRoute`          | Neither route ready             | Sin conexión activa; Reintentar / Ajustes                               | [es](screens/es/noRoute.png) · [en](screens/en/noRoute.png) · [pt](screens/pt/noRoute.png)                            |
| `nativeSetup`      | Sincronizado (manual) set-up    | open the native app and connect inside it                               | [es](screens/es/nativeSetup.png) · [en](screens/en/nativeSetup.png) · [pt](screens/pt/nativeSetup.png)                |
| `nativeMismatch`   | Native: incompatible version    | explicit error, no silent HID fallback                                  | [es](screens/es/nativeMismatch.png) · [en](screens/en/nativeMismatch.png) · [pt](screens/pt/nativeMismatch.png)       |
| `nativeAuthFailed` | Native: authentication failed   | connection.error + error.wrong_session                                  | [es](screens/es/nativeAuthFailed.png) · [en](screens/en/nativeAuthFailed.png) · [pt](screens/pt/nativeAuthFailed.png) |

### Display, arming, settings and mode switch

Dim (60 s or Atenuar) keeps the arm: the first full touch only wakes. Sleep (300 s) disarms; unlocking is a hold of at least 900 ms released inside the target. Ajustes (scrolls) holds Modo de control, Historial de sets and the manual Bloquear. The last successful mode choice survives a restart (settings v5, v1.7); the watch always boots disarmed.

| Fixture            | Screen                         | What it shows / rules                                           | Image                                                                                                                 |
| ------------------ | ------------------------------ | --------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------- |
| `lock`             | Disarmed (boot, sleep, safety) | one-line hold label; +/− disabled (UI-06)                       | [es](screens/es/lock.png) · [en](screens/en/lock.png) · [pt](screens/pt/lock.png)                                     |
| `dimmed`           | Dimmed · still armed           | 15% brightness, control.wake_hint                               | [es](screens/es/dimmed.png) · [en](screens/en/dimmed.png) · [pt](screens/pt/dimmed.png)                               |
| `asleep`           | Asleep · display off           | disarmed; wakes to the disarmed screen                          | [es](screens/es/asleep.png) · [en](screens/en/asleep.png) · [pt](screens/pt/asleep.png)                               |
| `settings`         | Settings                       | history, connection, mode, timers, lock, firmware               | [es](screens/es/settings.png) · [en](screens/en/settings.png) · [pt](screens/pt/settings.png)                         |
| `history`          | Set history                    | read-only from setHistory                                       | [es](screens/es/history.png) · [en](screens/en/history.png) · [pt](screens/pt/history.png)                            |
| `historyStale`     | Set history · stale            | sync.stale, never a false empty list                            | [es](screens/es/historyStale.png) · [en](screens/en/historyStale.png) · [pt](screens/pt/historyStale.png)             |
| `language`         | Language                       | native names; disarms                                           | [es](screens/es/language.png) · [en](screens/en/language.png) · [pt](screens/pt/language.png)                         |
| `connset`          | Connection                     | pair, forget                                                    | [es](screens/es/connset.png) · [en](screens/en/connset.png) · [pt](screens/pt/connset.png)                            |
| `forget`           | Forget device                  | confirmation (WATCH-09)                                         | [es](screens/es/forget.png) · [en](screens/en/forget.png) · [pt](screens/pt/forget.png)                               |
| `mode`             | Control mode                   | three preferences + Conexión activa card; saved in settings v5  | [es](screens/es/mode.png) · [en](screens/en/mode.png) · [pt](screens/pt/mode.png)                                     |
| `modeConfirm`      | Confirm switch                 | title + target preference and its hint, Cancelar / Confirmar    | [es](screens/es/modeConfirm.png) · [en](screens/en/modeConfirm.png) · [pt](screens/pt/modeConfirm.png)                |
| `modeUncertain`    | Uncertain-command check        | title only + Cancelar / Confirmar (PRD §5.7)                    | [es](screens/es/modeUncertain.png) · [en](screens/en/modeUncertain.png) · [pt](screens/pt/modeUncertain.png)          |
| `modeBusy`         | Switch while busy              | refused with error.busy, nothing changes                        | [es](screens/es/modeBusy.png) · [en](screens/en/modeBusy.png) · [pt](screens/pt/modeBusy.png)                         |
| `switching`        | Switching                      | disarmed, no commands                                           | [es](screens/es/switching.png) · [en](screens/en/switching.png) · [pt](screens/pt/switching.png)                      |
| `switchFailed`     | Switch failed                  | stays disarmed, explicit retry; no fallback                     | [es](screens/es/switchFailed.png) · [en](screens/en/switchFailed.png) · [pt](screens/pt/switchFailed.png)             |
| `saveFailed`       | Mode preference not saved      | full screen, Reintentar only; repeats just the save             | [es](screens/es/saveFailed.png) · [en](screens/en/saveFailed.png) · [pt](screens/pt/saveFailed.png)                   |
| `saveFailedSaving` | Saving again                   | Retry disabled while one write is in flight                     | [es](screens/es/saveFailedSaving.png) · [en](screens/en/saveFailedSaving.png) · [pt](screens/pt/saveFailedSaving.png) |
| `modeHidOnly`      | HID-only build                 | Automático and Sincronizado disabled: settings.mode_unavailable | [es](screens/es/modeHidOnly.png) · [en](screens/en/modeHidOnly.png) · [pt](screens/pt/modeHidOnly.png)                |

### Control mode: saved preference vs active connection

Three saved preferences, one radio each. The “Conexión activa” card shows the channel actually in use, so Automático never looks like a third scoreboard. The Ajustes row shows the saved preference. A native app that appears later is only reported here and in Conexión: the watch never switches or interrupts play.

| Fixture             | Screen                          | What it shows / rules                                  | Image                                                                                                                    |
| ------------------- | ------------------------------- | ------------------------------------------------------ | ------------------------------------------------------------------------------------------------------------------------ |
| `modeAutoSync`      | Automático · native active      | pref AUTOMATIC, effective Synchronized                 | [es](screens/es/modeAutoSync.png) · [en](screens/en/modeAutoSync.png) · [pt](screens/pt/modeAutoSync.png)                |
| `modeAutoHid`       | Automático · remote-only active | pref AUTOMATIC stays saved while HID is effective      | [es](screens/es/modeAutoHid.png) · [en](screens/en/modeAutoHid.png) · [pt](screens/pt/modeAutoHid.png)                   |
| `modeAutoNone`      | Automático · no connection      | connection.no_active_connection                        | [es](screens/es/modeAutoNone.png) · [en](screens/en/modeAutoNone.png) · [pt](screens/pt/modeAutoNone.png)                |
| `settingsAuto`      | Ajustes row                     | row shows the preference (Automático), not the channel | [es](screens/es/settingsAuto.png) · [en](screens/en/settingsAuto.png) · [pt](screens/pt/settingsAuto.png)                |
| `modeRemote`        | Solo mando (manual)             | pref HID, effective HID                                | [es](screens/es/modeRemote.png) · [en](screens/en/modeRemote.png) · [pt](screens/pt/modeRemote.png)                      |
| `modeConfirmAuto`   | Confirm new preference          | target name + hint; RequestModeChange(AUTOMATIC)       | [es](screens/es/modeConfirmAuto.png) · [en](screens/en/modeConfirmAuto.png) · [pt](screens/pt/modeConfirmAuto.png)       |
| `modeLateNative`    | Native app arrived late         | App nativa disponible; no switch, no interruption      | [es](screens/es/modeLateNative.png) · [en](screens/en/modeLateNative.png) · [pt](screens/pt/modeLateNative.png)          |
| `connsetLateNative` | Conexión · late native          | native_available + switch_required                     | [es](screens/es/connsetLateNative.png) · [en](screens/en/connsetLateNative.png) · [pt](screens/pt/connsetLateNative.png) |
| `saveFailedContext` | Save failure · connection lost  | Reintentar disabled until revalidated (open point)     | [es](screens/es/saveFailedContext.png) · [en](screens/en/saveFailedContext.png) · [pt](screens/pt/saveFailedContext.png) |

### Configuration values

Every value row in Ajustes opens a one-tap option list: no sliders, nothing to drag with sweaty fingers. Options that break the rules (dim brightness below brightness, dim before sleep) are shown but disabled. A value is saved the moment it is picked; if the save fails, a short message says so and the value stays for this session only. Option values are design proposals until validated on the panel.

| Fixture           | Screen                | What it shows / rules                                     | Image                                                                                                              |
| ----------------- | --------------------- | --------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------ |
| `settingsRemote`  | Ajustes · remote-only | no Historial de sets row in HID                           | [es](screens/es/settingsRemote.png) · [en](screens/en/settingsRemote.png) · [pt](screens/pt/settingsRemote.png)    |
| `brightness`      | Brightness            | 30–100 %, never at or below dim brightness                | [es](screens/es/brightness.png) · [en](screens/en/brightness.png) · [pt](screens/pt/brightness.png)                |
| `dimBrightness`   | Dim brightness        | 5–40 %, always below brightness                           | [es](screens/es/dimBrightness.png) · [en](screens/en/dimBrightness.png) · [pt](screens/pt/dimBrightness.png)       |
| `dimTimeout`      | Dim timeout           | 15 s–2 min, always before sleep                           | [es](screens/es/dimTimeout.png) · [en](screens/en/dimTimeout.png) · [pt](screens/pt/dimTimeout.png)                |
| `sleepTimeout`    | Sleep timeout         | 2–15 min; Nunca disabled until approved                   | [es](screens/es/sleepTimeout.png) · [en](screens/en/sleepTimeout.png) · [pt](screens/pt/sleepTimeout.png)          |
| `settingsSaveErr` | Value not saved       | settings.save_failed message; value kept for this session | [es](screens/es/settingsSaveErr.png) · [en](screens/en/settingsSaveErr.png) · [pt](screens/pt/settingsSaveErr.png) |
| `about`           | About                 | settings.about: firmware version and Bluetooth name       | [es](screens/es/about.png) · [en](screens/en/about.png) · [pt](screens/pt/about.png)                               |

## 9. Hardware assumptions to verify

- Display corner radius and safe area on the real CO5300 panel (56 px assumed).
- FT3168 behaviour with two touches and with sweat; whether a palm on the glass produces clicks.
- How the iPad web app receives commands: BLE HID key events only reach a focused page; sync needs a WebSocket host reachable from both devices.
- Whether the authority can mark “this removal crosses a game” in its state, so the watch never decides that itself.
- Haptic motor presence; outdoor legibility of 14–15 px labels.

## 10. Open points

These need a product decision or a document change; none is a blocker for building the simulator.

1. **iPad side:** moved to `PRD_iPad.md` (connection flow, seven proposed `remote.*` keys, protocol authority rules).
2. **`connection.switch_required` wording:** it points to Ajustes while being shown inside Ajustes. Proposed rewording in §4.
3. **Native errors:** on a version mismatch or failed authentication, the design offers Reintentar / Ajustes and **no** “Usar solo mando”, so an error never looks like a remote-only fallback. Confirm, or allow an explicit choice.
4. **Save failure with lost context:** Reintentar is disabled and the link state shows. The docs still don't define an abandon path; confirm whether one (back to Modo de control, still locked) is allowed.
5. **Sizes and option lists:** state button sizes as minimums (+ ≥ 88 px, − ≥ 72 px), and record the Configuration option lists.
6. **G0-dependent:**
   - session-code direction and format (`session` assumes the watch shows the code and the iPad enters it);
   - the 10 s discovery window (no countdown is drawn);
   - whether HID and GATT can be exposed together, or need mode-specific advertising (affects how long `discovering` lasts, not its design);
7. **Catalog scope:** mark `connection.bluetooth_off`, `permission_denied`, `select_watch` and `no_watch_found` as iPad-only in ARCH §18.3 (they are not used on the watch).
