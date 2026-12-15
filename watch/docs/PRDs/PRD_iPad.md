# PRD — Padel Watch Remote: iPad application (PWA + native Capacitor app)

| Field           | Value                                                                                                                                                                                                                                 |
| --------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Version         | 1.0 — iPad-scoped extract and extension of the v1.7 baseline                                                                                                                                                                          |
| Date            | 2026-12-15                                                                                                                                                                                                                            |
| Audience        | iPad design + development agent (React / TypeScript / Capacitor)                                                                                                                                                                      |
| Source of truth | `PRD.md` v1.7 and `ARCHITECTURE.md` v1.7 (watch + system). This document restates everything the iPad side must do and adds the iPad connection UI. If they disagree, the v1.7 documents win: raise the conflict instead of choosing. |
| Status          | Proposed requirements; React repository, iPad hardware and watch hardware not yet available to the author                                                                                                                             |

## 1. Purpose and how to use this document

A wrist watch (ESP32-S3, 410 × 502 touch display) lets padel players record points without walking to the iPad. The iPad runs the **existing React application, which stays the only scoring authority**. Your job is the iPad side:

1. **Remote mode in the existing React app.**

- A remote mode that accepts the watch's four commands (PWA: the existing Remote Controller path with user-configurable keys, no per-match opt-in; native sync opt-in decided in slice 13): add or remove a point for Team A or Team B.
  - Commands go through the **same use cases as the on-screen buttons**.
  - Team-specific point removal is a new domain capability (§6.4).

2. **PWA distribution (remote-only).** The watch acts as a Bluetooth keyboard (BLE HID). The PWA maps four keys to the four actions. There is no score feedback to the watch.
3. **Native distribution (synchronized).**
   - The same React app is packaged with Capacitor for iPadOS.
   - It connects to the watch over a custom BLE GATT service, authenticates, sends full score snapshots and answers each watch command with a correlated status and result.
   - It includes an **in-app connection flow** (§5.3) that you design within the existing app's design system.

The watch, its firmware and its screens are designed and built by other agents; don't change them. The contracts in §7 are shared with the firmware team and are frozen jointly at gate G0. Requirement IDs (REACT-, CORR-, SYNC-, I18N-, NFR-, T-) are the same as in the main PRD and must appear in your tasks, tests and pull requests. The new iPad UI requirements use the prefix **IPAD-** and are proposed for inclusion in the main PRD.

**Priorities:**

- **P0:** feasibility proof.
- **MVP:** required for the first release in either distribution.
- **SYNC-MVP:** required for the synchronized (native) release if gate G0 passes.
- **FUT:** not now.

## 2. Context

```mermaid
flowchart LR
    P[Player] --> W[Watch]
    W -->|PWA path: BLE HID keyboard| OS[iPadOS keyboard]
    OS --> PWA[React app in Safari / installed PWA]
    W <-->|Native path: authenticated BLE GATT| CAP[Capacitor app: CoreBluetooth bridge]
    CAP --> APP[Same React app]
    PWA --> ENGINE[Existing scoring engine + persistence]
    APP --> ENGINE
    P -->|Manual touch, always available| APP
    P -->|Manual touch, always available| PWA
```

| Distribution                     | Watch role                              | iPad role                                                     | What the watch gets back                                                |
| -------------------------------- | --------------------------------------- | ------------------------------------------------------------- | ----------------------------------------------------------------------- |
| PWA (Safari / installed web app) | BLE HID keyboard (HOGP)                 | OS keyboard host; your keyboard adapter                       | Nothing: no score, no acknowledgement                                   |
| Native (Capacitor, iPadOS)       | BLE peripheral with custom GATT service | BLE central via CoreBluetooth plugin or a small native bridge | Full score snapshot, command status, ACK/NACK, iPad-confirmation status |

**Hard constraints:**

- **Bluetooth only.** No Wi-Fi, Internet, mobile data, router, local server, WebSocket relay or cloud during a match. Both distributions must work with Wi-Fi and cellular **off** and Bluetooth **on**, after the app and match were prepared offline beforehand (NFR-06, REACT-08).
- **One engine.** Do not duplicate or rewrite padel scoring rules. Do not rewrite the React app. The native build shares the React engine, state and UI with the PWA.
- **One input route at a time.** Never let HID keyboard input and GATT commands both score in the same app instance. The native build should not mount the HID keyboard scoring adapter at all (REACT-10).
- **No Web Bluetooth.** Safari does not support it; the native path uses CoreBluetooth through Capacitor.
- The watch has its own modes (Automatic / Synchronized / Remote only), and its arming and locking are watch-local. The iPad never arms the watch, and the watch never approves anything on the iPad's behalf.

## 3. Scope

| In scope (iPad agent)                                                                                               | Out of scope                                                                           |
| ------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------- |
| Discovery of the existing React app: engine, history, persistence, routing, dialogs, offline, i18n (WP-00, CORR-01) | Watch firmware, watch UI, watch settings                                               |
| Remote mode: opt-in, indicator, guards, lifecycle (REACT-03…06)                                                     | Rewriting the scoring engine or unrelated screens                                      |
| HID keyboard adapter for the PWA (REACT-01, REACT-05)                                                               | Match creation/pause/end from the watch (FUT)                                          |
| Team-specific add/remove through existing use cases, including transactional correction (CORR-01…05)                | Global Undo changes (it may remain as is; it is not the watch's remove)                |
| Capacitor packaging and native BLE central adapter (REACT-10, SYNC-04/12)                                           | Wi-Fi, WebSocket, SoftAP, cloud relay                                                  |
| Authoritative score projection and snapshot publishing (SYNC-01/08)                                                 | Multiple watches, multiple courts, spectators                                          |
| Command handling: dedup ledger, status, ACK/NACK, iPad confirmation lifecycle (SYNC-02/03/09/10)                    | Login, ranking, payments, new backend services                                         |
| In-app connection flow and its localized copy (IPAD-UI-01…08, I18N-06/07)                                           | Native iOS app beyond the Capacitor wrapper and BLE bridge, unless separately approved |
| Tests, fixtures and offline evidence on a real iPad (§11)                                                           |                                                                                        |

## 4. Concepts and business rules (iPad view)

- **Authority.** The existing React engine decides every score change, game, set, tie-break and match end. The watch sends _intentions_. Snapshots sent to the watch are projections of committed state, never predictions.
- **Teams A and B** are stable identifiers in the app, not court sides. Changing ends does not change the mapping. Team names (if the app has them) are data. Send them as nullable strings, never translated, never used as identifiers.
- **Add point:** the same use case as the on-screen “+” for that team.
- **Remove point (team-specific):** remove the **most recent eligible scoring event of that team**, not the latest event overall and not “subtract 15”. Keep the order and identity of every other event. This may reopen a finished game or set (or a finished match if the app allows corrections). If it is not possible, reject without any change. Never substitute global Undo.
  - Example: 0–0 → A scores → 15–0 → B scores → 15–15 → remove A → 0–15. A second remove A is rejected with no change.
- **Remote mode:** PWA: the existing always-on Remote Controller path; keys configured in its screen (watch default A/Q/B/W by `event.code`); one press = one action; ignores repeat, IME, modified shortcuts, text fields, open dialogs and hidden/unfocused document; media-button behavior unchanged (PBW-134). Native sync: explicit enable per match, shown visibly, off on reload/match change/leaving the screen (slice 13).
- **Manual scoring always works**, with or without a watch, connected or not (REACT-07).
- **Eligible context:** an active match (or an explicitly correctable finished match) on the scoring screen, with no unrelated dialog open. Settings, edit screens, other dialogs, no match or the wrong match never accept remote scoring.
- **Honesty:** in the PWA the app cannot know which keyboard sent a key. Never show a fake “watch connected” indicator in the PWA. In the native app “connected” means an authenticated session; it is not proof that a command was applied (only ACK is).

## 5. User experience and flows

### 5.1 Remote mode in the scoring screen

- **PWA (PBW-117 decision):** no enable control and no per-match opt-in. The existing Remote Controller path stays available; the user configures keys in the existing configuration screen. **Native sync:** a clearly labelled control enables or disables remote mode for the current match; it starts **off** for every new match and after every reload.
- Native sync, when on: show the connected watch and session state persistently. PWA: no indicator (the app cannot know which keyboard sent a key).
- Remote actions update the score exactly as touch does (same animation and feedback rules as the existing app).
- Invalid remote actions follow the app's existing domain error UX. Rejections never change state.
- PWA: capture applies only on the eligible scoring screen; repeat, IME, modified shortcuts, text fields, open dialogs and hidden/unfocused document never score (no enable step, nothing to re-enable). Native sync: leaving the screen, changing match, backgrounding, page hide/unload or focus loss turns remote mode **off**; returning requires an explicit enable again.

### 5.2 PWA: keyboard (HID) setup — no in-app Bluetooth

1. The player pairs the watch (`Padel Remote-XXXX`) in **iPad Settings › Bluetooth**; the watch shows its own instructions.
2. The player opens the PWA, opens or resumes the match, checks the teams, and (once) maps the watch keys in the Remote Controller configuration if they differ from the defaults A/Q/B/W.
3. The watch asks the player to confirm that the PWA and the score are in front. The iPad does nothing for this step.
4. Keys A / Q / B / W (unmodified) map to add A / remove A / add B / remove B on the eligible scoring screen only.

The PWA must not pretend to detect the watch: an OS keyboard connection is not PWA readiness and carries no identity.

### 5.3 Native app: in-app connection flow (new UI — you design it)

Design this as a **small connection flow inside the existing app** (for example a sheet or panel opened from the scoring screen toolbar), using the app's own design system. **Do not redesign the scoring UI.** The iPadOS Bluetooth permission prompt belongs to the OS: design around it, not over it.

Required states (IPAD-UI-01…08):

| #   | State                                | What the user sees / can do                                                                                            | Copy keys (see §8)                                                                            |
| --- | ------------------------------------ | ---------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------- |
| 1   | Entry point                          | “Connect watch” action reachable from the scoring screen; shows current connection state when connected                | `remote.connect_watch`                                                                        |
| 2   | Bluetooth off                        | Explain and offer to open Settings; Cancel                                                                             | `connection.bluetooth_off`, `remote.open_settings`, `common.cancel`                           |
| 3   | Permission denied                    | Explain and offer to open the app's Settings page; Cancel                                                              | `connection.permission_denied`, `remote.open_settings`, `common.cancel`                       |
| 4   | Scanning                             | Scan **filtered by the Padel GATT service UUID**; progress row; Cancel                                                 | `connection.select_watch`, `remote.scanning`, `common.cancel`                                 |
| 5   | Select watch                         | List of found watches by advertised name (data, e.g. `Padel Remote-3F2A`) with signal indication; tap to connect       | `connection.select_watch`                                                                     |
| 6   | No watch found                       | Retry / Cancel; no technical detail                                                                                    | `connection.no_watch_found`, `common.retry`, `common.cancel`                                  |
| 7   | Connecting                           | Device row with state; Cancel                                                                                          | `connection.connecting`                                                                       |
| 8   | Session code (only if G0 selects it) | Enter the one-time code **shown on the watch** (current proposal); Confirm / Cancel; code is never logged or stored    | `connection.session_code_title`, `remote.enter_watch_code`, `common.confirm`, `common.cancel` |
| 9   | Authenticating                       | Progress; Cancel                                                                                                       | `connection.authenticating`                                                                   |
| 10  | Incompatible version                 | Clear error, Retry / Cancel; no fallback to keyboard                                                                   | `error.protocol_mismatch`, `connection.error`, `common.retry`                                 |
| 11  | Authentication failed                | Clear error, Retry / Cancel                                                                                            | `connection.error`, `error.wrong_session`, `common.retry`                                     |
| 12  | Connected, no active match           | Connected; remote toggle disabled with the reason                                                                      | `connection.connected`, `match.no_active`                                                     |
| 13  | Connected, remote off                | Remote toggle off; **handoff hint**: turn off remote in any other app/PWA and check it is the same match; Disconnect   | `remote.remote_control`, `remote.handoff_hint`, `remote.disconnect`                           |
| 14  | Remote on (synchronized)             | Toggle on; status “Synchronized”; Disconnect                                                                           | `sync.ready`, `mode.synchronized`, `remote.disconnect`                                        |
| 15  | Connection lost                      | Reconnecting state; Retry / Disconnect; remote scoring blocked until a fresh, authenticated session and snapshot exist | `connection.reconnecting`, `common.retry`, `remote.disconnect`                                |

Behaviour rules:

- Never show two transports enabled. The native build has **no** HID keyboard scoring route while GATT is authorized; if it is technically present, it must be unmounted.
- “Connected” requires an authenticated, version- and capability-compatible session. Before that, show progress or error states, never “connected”.
- The handoff hint exists because a player may switch from the PWA to the native app (or back). The iPad cannot shut down another app's keyboard route, so the operator must do it and verify the match.
- Show no secrets: no session code, keys or full Bluetooth addresses in UI, logs or diagnostics.
- Accessibility: every state reachable and readable with VoiceOver and Dynamic Type; status is never colour-only.
- Localize every string in es-ES (default), en and pt-BR through the app's existing i18n system (I18N-06). If none exists, add a minimal scoped catalog for the new UI only.

### 5.4 Native app: during a match

- Send a full snapshot after authentication and opt-in, and after **every** committed change, whether from the watch, manual touch or a correction. Snapshots are revision-numbered (§7.3).
- Each watch command gets correlated progress and one terminal result (ACK after commit, or NACK with a reason when nothing changed).
- **iPad confirmation:** if the existing workflow requires a confirmation dialog (for example a correction that reopens a finished game, set or match):
  - send `COMMAND_STATUS: AWAITING_CONFIRMATION` with a reason;
  - stage the change without committing and **without holding the mutation lock** while the human decides;
  - on approval, revalidate the match and revision, then commit once and ACK;
  - on decline, cancel or expiry, NACK with the reason (SYNC-09).
- A manual score change while that dialog is open makes the staged proposal stale: reject it with `STALE_REVISION`, never apply it.
- Keep the iPad scoring screen in the foreground and awake. No background or locked-iPad reception is promised. Advise Auto-Lock settings for matches; don't rely only on a wake-lock API.

### 5.5 Switching between PWA and native, and recovery

- The watch's mode switch happens on the watch. On the iPad side, the only rules are that one route scores at a time and that the operator verifies the same match.
- On a native disconnect:
  - revoke the session's scoring authorization;
  - keep the outcome ledger so the watch can later ask about a pending command (§7.4);
  - cancel any uncommitted staged confirmation if the session is invalidated.
- An already committed result stays committed and is reported if asked.
- Never migrate a match automatically between the PWA's and the native app's storage. Discover how the existing persistence works, and require the operator to select and verify the intended match.

## 6. Functional requirements

### 6.1 React integration

| ID       | Priority | Requirement                                                 | Acceptance criteria                                                                                                                                                                                                                                                                                                                       |
| -------- | -------- | ----------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| REACT-01 | P0       | Discover integration points; prove keyboard capture on iPad | With a physical Bluetooth keyboard on the active screen, A/B/Q/W trigger test actions; record iPadOS, Safari, browser vs installed PWA, results and conflicts. If it fails, block the HID decision.                                                                                                                                       |
| REACT-02 | MVP      | Reuse existing engine and use cases                         | A remote command and the matching touch give the same result for point, game, set, tie-break and match completion; no second engine.                                                                                                                                                                                                      |
| REACT-03 | MVP      | Remote mode and configuration (revised PBW-117)             | PWA: no per-match opt-in; reuse the existing Remote Controller configuration screen so the user maps the watch keys (default A/Q/B/W by event.code); touch and media buttons unchanged. Native sync (GATT): explicit opt-in, off on reload/match change; only one transport may dispatch; instructions never claim to identify the watch. |
| REACT-04 | MVP      | Filter context and focus                                    | Ignore key repeat, IME composition, modified shortcuts (Ctrl/Meta/Alt/Shift + key), text editing, dialogs and ineligible contexts; no action outside an active or explicitly correctable finished match.                                                                                                                                  |
| REACT-05 | MVP      | One intention per press                                     | Each valid key-down acts once; holding adds nothing; the next distinct press is accepted; no debounce that silently drops valid points.                                                                                                                                                                                                   |
| REACT-06 | MVP      | Safe lifecycle                                              | PWA: ignore events outside the eligible scoring screen, while a dialog is open or the document is hidden/unfocused; no duplicate listeners (including React StrictMode). Native sync: capture disabled on screen leave, match change, unload, visibility/focus loss; explicit re-enable.                                                  |
| REACT-07 | MVP      | Manual operation always available                           | Existing buttons work with the watch off or disconnected; manual changes reach the watch in synchronized mode.                                                                                                                                                                                                                            |
| REACT-08 | MVP      | Offline preparation, both distributions                     | Prepare app and match online if needed; then with Wi-Fi/data off and Bluetooth on: cold launch, manual scoring, PWA HID commands and native GATT sync work, and the result is durable. If login/backend needs Internet, log the blocker as a separate task.                                                                               |
| REACT-09 | MVP      | Feedback on iPad                                            | Accepted commands update the score normally; invalid ones change nothing and follow existing domain error UX.                                                                                                                                                                                                                             |
| REACT-10 | SYNC-MVP | Capacitor distribution                                      | Same React engine, state and UI as the PWA; native adapter uses CoreBluetooth via a supported plugin or native bridge; in-app Bluetooth connection, permission, authentication and opt-in; no HID scoring route while GATT is authorized.                                                                                                 |

### 6.2 Native synchronization (authority side)

| ID      | Priority      | Requirement                       | Acceptance criteria                                                                                                                                                                                                                                               |
| ------- | ------------- | --------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| SYNC-01 | SYNC-MVP      | Publish canonical score           | New match → watch shows confirmed 0–0; joining an existing match sends actual points, games, sets, set number, history, names, phase and scoring tags (advantage team, golden point, tie-break type) exactly as the iPad shows them.                              |
| SYNC-02 | SYNC-MVP      | Real acknowledgement              | Every command gets correlated progress / awaiting-confirmation status and one terminal ACK (after commit) or NACK (no mutation); unknown outcome is reported as `UNKNOWN_OUTCOME`, never as success or rejection.                                                 |
| SYNC-03 | SYNC-MVP      | Reconnect and deduplicate         | Fresh snapshot on reconnect; the same command ID never scores twice; old match/session, out-of-order and stale commands are rejected.                                                                                                                             |
| SYNC-04 | P0 / SYNC-MVP | Offline native BLE and security   | Prove Capacitor central ↔ ESP32-S3 GATT peripheral with authenticated session, framing and full round-trip with Wi-Fi and cellular off; test permission, reconnect, service discovery/bonding and coexistence with the watch's HID service. Document any blocker. |
| SYNC-05 | SYNC-MVP      | Bidirectional sync                | 0–0 → watch A+ → both 15–0; iPad B+ → both 15–15; watch A− → both 0–15.                                                                                                                                                                                           |
| SYNC-07 | SYNC-MVP      | Authoritative eligibility         | Each snapshot carries `allowedActions`; the engine still revalidates every command.                                                                                                                                                                               |
| SYNC-08 | SYNC-MVP      | Complete snapshot                 | Every snapshot carries team slots and name-or-null, current/last set number, games, sets, points, status, scoring situation, advantage team / tie-break type when applicable, and ordered completed-set history; corrections replace the whole snapshot.          |
| SYNC-09 | SYNC-MVP      | iPad confirmation is non-terminal | Awaiting-confirmation stays pending beyond the 2 s response deadline while the session is healthy; approve → one ACK after commit; decline/cancel/expiry → NACK with reason, no mutation.                                                                         |
| SYNC-10 | SYNC-MVP      | Delayed / uncertain commands      | Status requests return the recorded state; revision or context change invalidates obsolete proposals; link loss is uncertainty, not rejection; no duplicate, no old-match mutation.                                                                               |
| SYNC-12 | SYNC-MVP      | Native GATT transport             | Full v3 snapshots over framing v1 with bounded reassembly, app-level ACK, confirmation, reconnection and revision semantics; no partial display, no repeated application.                                                                                         |

### 6.3 iPad connection UI (new, proposed for the main PRD)

| ID         | Priority | Requirement                    | Acceptance criteria                                                                                                                                                                      |
| ---------- | -------- | ------------------------------ | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| IPAD-UI-01 | SYNC-MVP | Entry point and status         | “Connect watch” reachable from the scoring screen; current state (not connected / connecting / connected / synchronized / reconnecting) visible without opening the flow.                |
| IPAD-UI-02 | SYNC-MVP | Bluetooth off and permission   | Distinct states for Bluetooth off and permission denied, each with a path to the relevant iPad Settings page; the OS permission prompt is never imitated.                                |
| IPAD-UI-03 | SYNC-MVP | Scan and select                | Scan filtered by the Padel service UUID; list watches by advertised name; empty and timeout states with Retry; Cancel always available.                                                  |
| IPAD-UI-04 | SYNC-MVP | Authentication                 | Connecting, authenticating and (if G0 chooses it) session-code entry states; never shown as connected before authentication + compatible capabilities; codes never logged or stored.     |
| IPAD-UI-05 | SYNC-MVP | Errors                         | Incompatible version and authentication failure are explicit, with Retry; no silent fallback to the keyboard route.                                                                      |
| IPAD-UI-06 | SYNC-MVP | Remote enable after connection | Remote toggle disabled with reason when there is no active match; enabling shows the handoff hint (turn off the other app's remote, verify the same match); only one route ever enabled. |
| IPAD-UI-07 | SYNC-MVP | Loss and disconnect            | Reconnecting state; Retry / Disconnect; remote scoring blocked until a fresh authenticated session and snapshot.                                                                         |
| IPAD-UI-08 | MVP      | Localization and accessibility | All new strings in es-ES / en / pt-BR via the app's i18n; VoiceOver labels; Dynamic Type; no colour-only status; no raw protocol codes shown.                                            |

### 6.4 Team-specific correction (existing engine)

| ID      | Priority | Requirement                               | Acceptance criteria                                                                                                                                                                                                                                                         |
| ------- | -------- | ----------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| CORR-01 | P0       | Discover history and correction semantics | Inspect the real repo for durable ordered point history, rule configuration, replay/restore, undo/finalization and side effects; agree a feasible atomic path before the contract freeze. Missing history needs an explicit migration/scope decision, not a fake decrement. |
| CORR-02 | MVP      | Independent add/remove for both teams     | Four distinct actions through existing use cases; 15–15 then A− gives 0–15; B− removes only B's latest eligible event; no global Undo substitution.                                                                                                                         |
| CORR-03 | MVP      | Corrections across transitions            | Fixtures for points that ended a game, set, tie-break and match; recalculate with preserved order and configuration where allowed; reject atomically with a reason when replay or finalization forbids it; never a negative score.                                          |
| CORR-04 | MVP      | Safe rejection and persistence            | No eligible point, stale/wrong match, invalid history or persistence failure leaves state and history intact; consistent after reload.                                                                                                                                      |
| CORR-05 | MVP      | Concurrency and parity                    | Manual and remote actions serialized; rapid corrections never overwrite each other; repeated GATT command ID never applies twice; HID repeat ignored; on-screen correction UI and watch use the same use case.                                                              |

Proposed domain flow (adapt to the real code):

```text
handle(action, currentMatch, optionalExpectedRevision):
  serialize with manual and other remote mutations
  check active/correctable match, context, mode and revision
  if add: prepare candidate via existing scoring use case (no commit before any required confirmation)
  if remove:
    find latest eligible scoring event for the selected stable team ID
    if none: reject NO_ELIGIBLE_POINT (no mutation)
    build candidate history without that one event; keep other event IDs/order
    replay with the existing engine and effective match configuration
    if replay invalidates later events or violates finalization policy: reject
    validate score, game/set history, serving and match status
  if confirmation is required: stage the proposal, release the mutation lock,
    report AWAITING_CONFIRMATION; on approval re-lock and revalidate context/revision
  commit candidate history + derived state + revision atomically (or roll back)
  publish committed state and result
```

### 6.5 Localization

| ID      | Priority | Requirement                               | Acceptance criteria                                                                                                                                                    |
| ------- | -------- | ----------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| I18N-06 | MVP      | New remote UI uses the app's localization | es-ES / en / pt-BR for all new labels, instructions, errors and accessible names, without rewriting unrelated screens; the app's locale is independent of the watch's. |
| I18N-07 | MVP      | Reason-code localization                  | Every NACK reason and confirmation reason (§7.5) has local copy in all three languages; unknown reason → generic error; no raw codes or watch-supplied prose shown.    |

## 7. Contracts shared with the watch (freeze jointly at G0)

### 7.1 HID v2 keyboard mapping (PWA)

| Action           | DOM `event.code` | HID usage (page 0x07) |
| ---------------- | ---------------- | --------------------- |
| `ADD_POINT_A`    | `KeyA`           | 0x04                  |
| `REMOVE_POINT_A` | `KeyQ`           | 0x14                  |
| `ADD_POINT_B`    | `KeyB`           | 0x05                  |
| `REMOVE_POINT_B` | `KeyW`           | 0x1A                  |

- No modifiers, no auto-repeat. Legacy `U` (global Undo) is **not** mapped.
- Map by `event.code`. Fall back to `event.key` only with evidence from real keyboard layouts and a contract update.
- HID carries no match ID or revision: context guards (repeat, IME, dialogs, focus/visibility) and user-chosen keys are the only protection.
- Install the window listener only in an eligible context and remove it on cleanup.

Illustrative guard (adapt to real lifecycle):

```ts
function handleRemoteKeyDown(event: KeyboardEvent, ctx: RemoteInputContext) {
  if (
    !ctx.enabled ||
    ctx.mode !== 'hid' ||
    !ctx.activeMatchId ||
    !ctx.isScoreScreenActive ||
    ctx.isDialogOpen ||
    document.visibilityState !== 'visible' ||
    !document.hasFocus() ||
    event.defaultPrevented ||
    event.repeat ||
    event.isComposing ||
    event.ctrlKey ||
    event.metaKey ||
    event.altKey ||
    event.shiftKey
  )
    return;
  const path = event.composedPath().filter((n): n is HTMLElement => n instanceof HTMLElement);
  if (
    path.some(
      (el) =>
        el.isContentEditable ||
        el.matches(
          'input,textarea,select,[role="textbox"],[role="combobox"],[data-remote-input-ignore]'
        )
    )
  )
    return;
  const action = byCode[event.code];
  if (!action || !ctx.canDispatch(action)) return;
  event.preventDefault();
  ctx.dispatch(action);
}
```

`event.isTrusted` is not hardware authentication. `canDispatch` consults the engine and never re-implements rules.

### 7.2 GATT service (proposed; UUIDs allocated at G0)

| Characteristic   | Properties              | Direction   | Content                                                                            |
| ---------------- | ----------------------- | ----------- | ---------------------------------------------------------------------------------- |
| `DeviceInfo`     | read                    | watch → app | Protocol versions, frame limits, firmware version, supported modes (no match data) |
| `WatchMessages`  | indicate / notify       | watch → app | HELLO, COMMAND, STATUS_REQUEST, SNAPSHOT_REQUEST, liveness                         |
| `AppMessages`    | write with response     | app → watch | HELLO/handshake, SNAPSHOT, ACK/NACK, COMMAND_STATUS, liveness                      |
| `SessionControl` | write / read / indicate | both        | Bounded authentication and session lifecycle                                       |

- Use an encrypted, bonded link plus an **application-level session proof**. A short code alone is not sufficient: rate-limit, expire, and never log credentials.
- A successful ATT write or indication is link delivery only, **not** a business acknowledgement.
- Handle: permission denied / Bluetooth off, subscription removal, service cache and rediscovery, background/foreground transitions, invalidated app context.
- On disconnect: revoke authorization, invalidate the live session, keep the outcome ledger.
- Native integration: detect runtime with `Capacitor.isNativePlatform()` and `getPlatform() === 'ios'` at the composition root, and mount only the GATT adapter.
  - Configure the Bluetooth usage description.
  - Implement scan by service UUID, connect, discover, subscribe, write and disconnect, with lifecycle handling.
  - Pin plugin, Xcode and iPadOS deployment versions at G0.

### 7.3 Logical protocol v3 (JSON over framing v1)

Every message carries `v:3`, `type`, `sessionId`, and `matchId` (nullable only for no-active-match/session-level messages). Commands and status requests carry `controllerId` and `commandId`. IDs are bounded opaque strings; revisions are non-negative safe integers. Revision increments on **any** change to the projection (score, names, rules, eligibility, history), not on heartbeats or progress-only status.

```json
{"v":3,"type":"HELLO","controllerId":"watch-01","sessionId":"s-01","matchId":null,"client":{"platform":"IPADOS","runtime":"CAPACITOR","appVersion":"1.0.0"},"capabilities":["SCORE_SYNC","TEAM_NAMES","SET_HISTORY","COMMAND_ACK","COMMAND_CONFIRMATION"],"framingVersion":1}
{"v":3,"type":"COMMAND","sessionId":"s-01","controllerId":"watch-01","matchId":"m-01","commandId":"c-010","expectedRevision":17,"action":"ADD_POINT_A"}
{"v":3,"type":"SNAPSHOT","sessionId":"s-01","matchId":"m-01","revision":18,"status":"ACTIVE","currentSetNumber":2,
 "teams":[{"slot":"A","name":null},{"slot":"B","name":null}],
 "score":{"points":["15","30"],"games":[3,2],"sets":[1,0]},
 "scoring":{"situation":"REGULAR","advantageTeam":null,"tieBreakType":null},
 "setHistory":[{"setNumber":1,"kind":"STANDARD","games":[6,4],"tieBreakPoints":null,"winner":"A"}],
 "allowedActions":["ADD_POINT_A","REMOVE_POINT_A","ADD_POINT_B","REMOVE_POINT_B"]}
{"v":3,"type":"COMMAND_STATUS","sessionId":"s-01","matchId":"m-01","commandId":"c-011","status":"AWAITING_CONFIRMATION","revision":18,"confirmationReason":"CROSS_BOUNDARY_CORRECTION","confirmationExpiresInMs":120000}
{"v":3,"type":"STATUS_REQUEST","sessionId":"s-01","controllerId":"watch-01","matchId":"m-01","commandId":"c-011"}
{"v":3,"type":"ACK","sessionId":"s-01","matchId":"m-01","commandId":"c-011","revision":19,"status":"APPLIED"}
{"v":3,"type":"NACK","sessionId":"s-01","matchId":"m-01","commandId":"c-011","revision":18,"status":"REJECTED","reason":"CONFIRMATION_DECLINED"}
```

| Snapshot field               | Rule                                                                                                                                                                                                |
| ---------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `status`                     | `ACTIVE`, `FINISHED` or `NO_ACTIVE_MATCH`. For no active match: null matchId, set number, score and scoring; empty history and actions.                                                             |
| `currentSetNumber`           | 1-based current set; last played set when finished; never derived on the watch.                                                                                                                     |
| `teams`                      | Exactly two, A then B; `name` is a required nullable string (trim empty to null; max 64 code points / 256 UTF-8 bytes, sanitized).                                                                  |
| `score.points`               | `0`, `15`, `30`, `40`, `AD` in regular play; digit strings in tie-breaks.                                                                                                                           |
| `score.games` / `score.sets` | A/B non-negative integers.                                                                                                                                                                          |
| `scoring.situation`          | `REGULAR`, `DEUCE`, `ADVANTAGE`, `GOLDEN_POINT`, `TIE_BREAK`, as the engine says, never inferred from 40–40. `advantageTeam` only for ADVANTAGE; `tieBreakType` (`SET`/`MATCH`) only for TIE_BREAK. |
| `setHistory`                 | Ordered completed sets: `setNumber`, `kind` (`STANDARD`/`MATCH_TIE_BREAK`), `games` or null, `tieBreakPoints` or null, `winner`. No unfinished set.                                                 |
| `allowedActions`             | Unique subset of the four action IDs.                                                                                                                                                               |

Proposed bounds (validate at G0): 64 code points per name, 16 completed sets (raise rather than truncate), 8 KiB logical frame.

- Send the ACK together with (or immediately before) the full snapshot at the committed revision.
- `STATUS_REQUEST` returns the recorded progress or terminal response. If the outcome cannot be established (for example it expired from the ledger), answer `COMMAND_STATUS` with `UNKNOWN_OUTCOME`, never a NACK.
- Liveness: PING/PONG (or equivalent) at the application level. PONG carries the current match/session and revision, so an unchanged snapshot stays fresh. `SNAPSHOT_REQUEST` returns a full snapshot.
- A heartbeat never resolves a command.

### 7.4 Session, dedup and concurrency rules (authority)

- One authenticated controller per active match. Reject unknown versions, unauthenticated messages, wrong scope and malformed or oversize values; never reveal unrelated match data.
- Serialize manual and remote mutations. Validate `expectedRevision` before proposing and again before committing after confirmation.
- Keep a **command outcome ledger** (bounded; proposed ≥ 10 minutes after the terminal result):
  - the same `commandId` with the same payload returns the existing progress or outcome and never re-runs scoring;
  - the same ID with a different payload is rejected.
- Never hold the mutation lock while a human decides. Cancel/expiry racing an approval must resolve atomically to exactly one terminal outcome.
- A match change, explicit remote disable or invalidated session cancels any uncommitted staged proposal.

### 7.5 Reason codes (stable on the wire; localize on the iPad)

| Code                                                                      | Meaning on the iPad side                                                                       |
| ------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------- |
| `NO_ELIGIBLE_POINT`                                                       | Remove requested but that team has no eligible event                                           |
| `NOT_ALLOWED`                                                             | Generic domain guard                                                                           |
| `STALE_REVISION`                                                          | Revision changed (including manual edit during a confirmation)                                 |
| `INVALID_HISTORY`                                                         | Replay unsafe                                                                                  |
| `PERSISTENCE_FAILED`                                                      | Only if rollback/no mutation is guaranteed; otherwise `UNKNOWN_OUTCOME`                        |
| `WRONG_SESSION` / `WRONG_MATCH`                                           | Scope mismatch                                                                                 |
| `BUSY`                                                                    | A distinct command while another is pending (never for a status request about the pending one) |
| `NO_ACTIVE_MATCH`, `REMOTE_DISABLED`, `INELIGIBLE_CONTEXT`                | No match, remote mode off, wrong screen/dialog                                                 |
| `MATCH_FINISHED` / `MATCH_FINALIZED`                                      | Ordinary increment after the end / correction blocked by finalization policy                   |
| `CONFIRMATION_DECLINED`, `CONFIRMATION_CANCELLED`, `CONFIRMATION_EXPIRED` | iPad dialog outcomes                                                                           |
| `INVALID_ACTION`, `PROTOCOL_MISMATCH`, `UNKNOWN`                          | Malformed / version / anything else                                                            |

Confirmation reasons: `CROSS_BOUNDARY_CORRECTION`, `COMPLETED_MATCH_CORRECTION`, `OTHER`.

### 7.6 BLE framing v1 (reference; freeze before implementation)

- **Header:** each fragment starts with a 12-byte binary header:
  - `version` u8 and `flags` u8 (reserved 0);
  - `messageId` u32 LE;
  - `chunkIndex` u16 LE and `chunkCount` u16 LE;
  - `totalBytes` u16 LE.
- **Payload:** the payload is the rest of the characteristic value. Logical payload ≤ 8192 bytes initially, chunk count ≤ 1024. Support the 20-byte baseline value size; use the negotiated size when larger.
- **Ordering:** one in-flight message per direction, no interleaving inside a message.
- **Validation:**
  - validate index, count and length, then UTF-8 and the full schema **only after reassembly**;
  - ignore an identical duplicate fragment; a conflicting duplicate or a missing or out-of-order fragment is rejected or recovered explicitly;
  - a partial frame never updates state.
- **Timeouts and reset:** proposed 5 s reassembly timeout. Clear buffers on session or epoch change. Message IDs are monotonic per connection.
- **Write path:** serialize writes with bounded backpressure. On failure, discard the incomplete frame and recover via snapshot/status, never by blindly resending a COMMAND.

### 7.7 Timers (proposed; measure at G0)

Heartbeat 2 s; liveness stale after 6 s; initial command response 2 s; pending-status refresh every 2 s; status-response deadline 6 s; iPad confirmation modal expiry 120 s (policy, configurable; `confirmationExpiresInMs` may be null if there is no deadline). Human decision time is never a transport failure.

## 8. Copy (all three languages)

Shared keys already in the v1.7 catalogs and used by the iPad UI:

- `connection.select_watch`, `no_watch_found`, `bluetooth_off`, `permission_denied`, `authenticating`, `connecting`, `connected`, `reconnecting`, `error`, `session_code_title`;
- `error.protocol_mismatch`, `error.wrong_session`;
- `match.no_active`, `sync.ready`, `mode.synchronized`;
- `common.cancel`, `retry`, `confirm`;
- all `error.*` and `confirm.*` reason keys (§7.5).

**Proposed new keys (React catalog only; add to PRD §5.6 / ARCH §18.3 after approval):**

| Key                       | es-ES                                                                 | en                                                                      | pt-BR                                                           |
| ------------------------- | --------------------------------------------------------------------- | ----------------------------------------------------------------------- | --------------------------------------------------------------- |
| `remote.connect_watch`    | Conectar reloj                                                        | Connect watch                                                           | Conectar relógio                                                |
| `remote.scanning`         | Buscando relojes…                                                     | Looking for watches…                                                    | Procurando relógios…                                            |
| `remote.open_settings`    | Abrir Ajustes                                                         | Open Settings                                                           | Abrir Ajustes                                                   |
| `remote.enter_watch_code` | Introduce el código que muestra el reloj                              | Enter the code shown on the watch                                       | Digite o código exibido no relógio                              |
| `remote.remote_control`   | Mando remoto                                                          | Remote control                                                          | Controle remoto                                                 |
| `remote.disconnect`       | Desconectar                                                           | Disconnect                                                              | Desconectar                                                     |
| `remote.handoff_hint`     | Desactiva el mando en la otra app y comprueba que es el mismo partido | Turn off remote control in the other app and check it is the same match | Desative o controle no outro app e confira se é a mesma partida |

You will also need copy for the PWA remote-mode toggle, its indicator and the key-mapping hint. Propose those keys in all three languages and flag them for the main documents; don't hard-code text.

## 9. Design guidance for the iPad agent

- Reuse the existing app's design system: components, typography, colours, spacing, motion. The watch's dark AMOLED style does **not** apply to the iPad.
- Keep the connection flow small and modal or sheet-like. The scoring screen stays as it is, with one entry point and a compact status indicator.
- Team identity on the iPad follows the existing app. Don't introduce the watch's purple/orange unless the app already uses team colours.
- Deliver for review before implementation (gate: product review):
  - high-fidelity mockups of all states in §5.3 and of the remote-mode toggle/indicator, in all three languages, at the app's supported iPad sizes and orientations;
  - copy deltas;
  - a component mapping to the existing React code.
- No fake data presented as real: any prototype must be clearly labelled and must not imply a real Bluetooth link or real acknowledgements.

## 10. Non-functional requirements (iPad-relevant)

| ID     | Target                                                                                                                                                                           |
| ------ | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| NFR-01 | p95 ≤ 300 ms from a valid watch tap to the visible iPad change on a stable link (≥ 100 samples).                                                                                 |
| NFR-02 | 200 deliberate presses (all four actions) without duplicates or loss in a controlled match.                                                                                      |
| NFR-06 | No Wi-Fi, Internet, mobile data, router or gateway during a prepared offline match; no new personal data or mandatory telemetry.                                                 |
| NFR-09 | Prove HID in real iPad Safari and the installed PWA (if used), and GATT in the installed Capacitor app; record iPadOS, app, plugin and firmware versions.                        |
| NFR-13 | Sync p95 ≤ 300 ms both ways for commands without human confirmation and for manual iPad edits; measure tap→waiting-status and approve→committed separately; human time excluded. |
| NFR-14 | 200 mixed add/remove plus loss/duplicate/reorder fault injection: no duplicate mutation or wrong-match update.                                                                   |

## 11. Mandatory edge cases and tests

| Scenario                                                                            | Expected                                                                                                             |
| ----------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------- |
| Typing in a text field, conventional keyboard use                                   | Only eligible keys in active remote mode act; no hardware-origin claim                                               |
| iPad sleep, app switch, dialog, focus loss                                          | Remote mode off; explicit re-enable; check score                                                                     |
| Reload / match change (native sync)                                                 | Remote mode off; no restored opt-in; old-match messages never applied. PWA: configured keys stay; guards still apply |
| Remove A after B scored                                                             | Latest eligible A event removed; B kept                                                                              |
| Remove at 0 in the current game                                                     | Consult history; may reopen a finished game; never reject just because of 0                                          |
| Replay or persistence failure                                                       | Atomic rejection; history intact                                                                                     |
| Duplicate command / lost ACK / stale revision                                       | Deduplicate or reject; status query returns the ledger result; no blind retry                                        |
| Confirmation open > 2 s; approve / decline / cancel / expire; manual edit meanwhile | Watch keeps waiting; exactly one terminal outcome; stale proposal rejected                                           |
| Fragmented snapshot; duplicate/malformed/missing chunk                              | No partial state, no duplicate action; bounded recovery                                                              |
| Bluetooth off, permission denied, stale service cache                               | Explicit localized state; recovery path; session invalid → authorization revoked                                     |
| PWA and native both open                                                            | Only one route may score; handoff hint; operator verifies the match                                                  |
| Cold launch offline (Wi-Fi/data off)                                                | Both distributions work as prepared; durable result                                                                  |

Tests from the main matrix owned or co-owned by the iPad side:

- **PWA keyboard and remote mode:** T-01 (real keyboard), T-02 (parity), T-03/04/05 (opt-in, filters, StrictMode), T-06 (manual and offline), T-16 (fixtures), T-25 (localized remote UI).
- **Correction:** T-27/28 (correction engine).
- **Native sync:** T-30/31 (sync and dedup), T-32/54 (real iPad PWA + Capacitor, permissions, offline), T-36/37/38 (projection, confirmation, recovery), T-43 (latency split), T-53 (framing fixtures).
- Also run the iPad side of T-52/55 together with the watch team.

Shared fixtures: `contracts/hid-v2-fixtures.json`, `contracts/sync-v3.schema.json` + `sync-v3-fixtures.json`, `contracts/ble-framing-v1-fixtures.json` (C++ and TypeScript golden fixtures).

## 12. Delivery plan and dependencies

| Step                 | Work                                                                                                                    | Depends on                          | Exit                                       |
| -------------------- | ----------------------------------------------------------------------------------------------------------------------- | ----------------------------------- | ------------------------------------------ |
| D0 (WP-00, CORR-01)  | Discovery report: state manager, use cases, history, replay, finalization, persistence, routing, dialogs, offline, i18n | Repo access                         | Report + ADR notes; correction path agreed |
| D1 (REACT-01, WP-11) | Keyboard spike on real iPad (Safari + PWA); Capacitor BLE spike against a test peripheral, then the ESP32-S3            | iPad; watch hardware when available | PASS / FAIL / BLOCKED evidence (G0)        |
| D2 (WP-14)           | Team-specific correction in the engine + tests                                                                          | D0                                  | T-27/28 pass                               |
| D3 (WP-02)           | Remote mode, HID adapter, guards, localized UI                                                                          | D0, contract freeze                 | T-02…06/25 pass                            |
| D4 (design)          | iPad connection flow + remote toggle mockups, copy, review                                                              | D0                                  | Product approval                           |
| D5 (WP-13)           | Native GATT adapter, framing, session, ledger, confirmation, connection UI                                              | G0 pass, D2, D4                     | T-30/31/36–38/53/54 pass                   |
| D6 (WP-09)           | Real iPad + watch acceptance, offline, latency                                                                          | Hardware                            | G4 evidence                                |

Freeze the v3 schema, framing v1, reason codes and GATT UUIDs **jointly** with the firmware team (WP-01/WP-13). If any physical gate fails, record it as BLOCKED with evidence; never fabricate results. An HID-only interim release needs explicit approval.

## 13. Open questions (resolve before or at G0)

1. Real React architecture, history granularity and whether historical corrections are feasible (CORR-01).
2. Offline readiness of login/backend and match persistence in both distributions.
3. Capacitor plugin choice (community BLE plugin vs small CoreBluetooth bridge), iPadOS deployment target, signing/distribution.
4. Session authentication method and code direction (current proposal: the watch shows the code, the iPad enters it), code lifetime and rate limiting.
5. HID + GATT coexistence on the same watch and iPadOS service caching; whether mode-specific advertising is needed.
6. Whether PWA and native share or separate match storage (no automatic migration either way).
7. Approval of the seven `remote.*` keys (§8) and of the IPAD-UI requirements for the main PRD.
