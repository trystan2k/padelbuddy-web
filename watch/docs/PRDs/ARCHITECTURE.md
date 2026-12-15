# Software Architecture — Padel Watch Remote

| Field        | Value                                                                                             |
| ------------ | ------------------------------------------------------------------------------------------------- |
| Version      | 1.7 — proposed baseline                                                                           |
| Date         | 2026-12-14                                                                                        |
| Status       | Implementation design; not validated on physical hardware                                         |
| Requirements | [PRD.md](./PRD.md)                                                                                |
| Strategy     | Simulator-first, ports and adapters, incremental integration                                      |
| Revision     | Product-approved dual BLE transport, native Capacitor integration, Automatic mode and settings v5 |

## 1. Purpose and interpretation rules

Design the ESP32-S3 watch firmware and an extension to the existing iPad React application. The MVP requires independent add/remove for each team. Prefer a bidirectional authenticated scoreboard if the early P0 gate passes; retain Bluetooth Low Energy HID (HOGP, external keyboard) as fallback. React and its existing scoring engine remain the match authority. Share LVGL UI and control logic between desktop and hardware. No authoritative score is calculated on the watch.

This document proposes decisions and technical contracts; it is not executable code or test evidence. PRD governs observable behavior; raise a decision issue and align both documents if they disagree. Class/folder names are reference designs: adapt to actual repository conventions while preserving interfaces, invariants and acceptance criteria. React source has not been supplied; do not assume Redux, Zustand, TanStack, Vite or a particular backend.

Version 1.1 requires complete watch localization in Spanish (Spain), English and Brazilian Portuguese. Spanish is the default and fallback; language choice is independent of BLE, match state and React's locale. Version 1.2 retains existing requirement, test, ADR and work-package IDs, but supersedes the proposed three-command HID v2 with HID v2 (four actions; A/B additions retained, U retired). Locale resources and tests remain mandatory. Protocol and topology choices require the gates below. Any Spanish-only release requires a documented feasibility blocker and explicit approval. Version 1.3 retains the prior IDs, updates the synchronized wire contract to v3 and settings to schema v3, and incorporates the supplied prototype plus the explicit dimmed/asleep product decision. Version 1.4 records the approved stacked layout and waives alternative concepts; adds Settings mode selection and set history, locked-footer and 900 ms hold, width-based name ellipsis and updated localization. Version 1.5 closes the review items with explicit mode-switch events, an operator verification dialog, durable preferred mode (settings schema v4) and canonical stale-history text. Version 1.6 records the product-approved full-screen save-failure state and save-only Retry after old-channel fencing and new-context verification; separates locale tests from schema migration tests. Version 1.7 approves dual BLE transport and Automatic preference; supersedes Wi-Fi/WebSocket topology. Hardware and React repository still unavailable.

## 2. System context

```mermaid
flowchart LR
    P[Player] --> W[ESP32-S3 watch]
    W -->|HID fallback only| OS[iPadOS keyboard]
    OS --> WEB[Foreground React application]
    W <-->|Authenticated BLE GATT| NATIVE[Capacitor / CoreBluetooth bridge]
    NATIVE <-->|Native adapter| WEB
    P -->|Manual touch| WEB
    WEB --> ENGINE[Existing scoring engine / correction use cases]
    ENGINE --> STORE[Existing authority and persistence]
    ENGINE --> DISPLAY[iPad scoreboard]
```

### 2.1 Authority and boundaries

| Component                 | Responsibility                                                                                                      | Does not do                                               |
| ------------------------- | ------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------- |
| Watch                     | Accept four intentions, arm/disarm, emit commands, present link state and read-only confirmed snapshot in sync mode | Calculate score, own history or claim HID applied a point |
| iPadOS                    | Pair and deliver HID input to focused app                                                                           | Guarantee business processing                             |
| React remote adapter      | Map HID or authenticated GATT command to same guarded use cases                                                     | Identify originating HID keyboard, duplicate engine       |
| Existing engine/authority | Apply scoring and transactional team-specific corrections; own history, match, revision and persistence             | Depend on hardware or LVGL                                |
| Capacitor BLE bridge      | Native central, discovery, writes and notifications, framing and session setup                                      | Become a second scoring authority                         |
| Simulator                 | Shared UI/core with mocked HID and sync transport, fixtures                                                         | Emulate RF, physical display or actual iPadOS             |

Only one active input transport per controller/session; in HID operation no scoreboard or business ACK. PWA receives OS keyboard events; native Capacitor app is BLE central and uses custom GATT on the watch. Both work with Wi-Fi/data disabled during prepared offline play. No external infrastructure. Automatic chooses an effective channel during disarmed setup only; selection never arms controls.

## 3. Platform, stack and version matrix

### 3.1 Reference hardware

The supplied listing shows ESP32-S3, 2.06-inch AMOLED touch display, 410 × 502, QSPI. Reference candidate is Waveshare ESP32-S3-Touch-AMOLED-2.06, not confirmed as the exact SKU. The candidate's official documentation specifies:

| Item             | Reference model                        |
| ---------------- | -------------------------------------- |
| SoC              | ESP32-S3, BLE and 2.4 GHz Wi-Fi        |
| Memory           | 32 MB Flash, 8 MB PSRAM                |
| Display          | CO5300, QSPI, 410 × 502                |
| Touch            | FT3168, I2C                            |
| Power management | AXP2101                                |
| IMU              | QMI8658 (not needed for MVP)           |
| BSP              | `waveshare/esp32_s3_touch_amoled_2_06` |

Review schematic and real revision examples before setting pins, polarity, wake source, partitions or accessing PMIC. Battery, vibration motor, programmable side buttons, IP rating and flash cables remain unknown. Listing does not establish sports durability. If model differs, replace BSP while preserving core/UI/contracts, or raise a decision if infeasible.

### 3.2 Proposed stack

| Layer             | Choice                                                                                 | Policy                                                                                                             |
| ----------------- | -------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------ |
| Shared core       | C++17 or later supported by both targets                                               | No ESP-IDF, SDL, LVGL or OS dependencies                                                                           |
| UI                | LVGL 9                                                                                 | Pin identical exact version for host and firmware                                                                  |
| Firmware          | ESP-IDF + CMake + FreeRTOS                                                             | Start by evaluating ESP-IDF 5.5.5 cited by vendor repo; 6.0.2 is documented alternative. No mixed SDKs without ADR |
| BSP               | Official Waveshare component                                                           | Pin version/lock; prefer vendor drivers                                                                            |
| BLE               | One ESP-IDF stack supporting HOGP and custom GATT; evaluate Bluedroid baseline         | Prove coexistence/service cache, security and reconnection; select stack at G0                                     |
| iPad native       | Capacitor + compatible @capacitor-community/bluetooth-le or small CoreBluetooth bridge | Pin versions and iOS deployment target after G0; same React engine; no Web Bluetooth dependency                    |
| Desktop           | CMake, SDL2, LVGL, host C++ toolchain                                                  | macOS/Linux; 410 × 502 window                                                                                      |
| Localization      | Compiled UTF-8 catalogs and shared LVGL font assets                                    | No runtime language downloads; deterministic catalog checks                                                        |
| Core tests        | Catch2 v3 or existing standard framework                                               | CTest, pinned dependency                                                                                           |
| Web tests         | Existing tooling (Vitest/RTL and Playwright if available)                              | No unnecessary tooling migration                                                                                   |
| CI                | GitHub Actions (proposal)                                                              | Linux for core/firmware, macOS where needed                                                                        |
| Watch persistence | NVS and stack-managed bonding storage                                                  | Separate settings and BLE credentials                                                                              |
| Firmware emulator | esp-emu optional                                                                       | Independent compatibility gate; not required for MVP                                                               |

**Version gate (E0):** run vendor LVGL demo, resolve exact BSP/LVGL/IDF versions and compile target; build isolated BLE HID example using same SDK. Record tags/commits, compiler, BSP, LVGL, SDK, SDL and host OS in `docs/toolchain.md`. Commit `dependencies.lock`, manifests, sdkconfig defaults and host LVGL lock. Do not claim compatibility until compiled. Vendor reference lists ESP-IDF 5.5.5 and 6.0.2 examples; this does not establish compatibility of arbitrary component combinations. Validate font-generation tooling in the same gate.

## 4. Logical architecture and dependencies

```mermaid
flowchart TD
  UI[UI / LVGL screens + presenter] --> APP[Application / Controller]
  UI --> LOC[Localization catalogs and fonts]
  APP --> DOMAIN[Core: actions + state reducer]
  APP --> PORTS[Ports: transport, settings, clock, device feedback, display power]
  HOST[Desktop adapters / mock + SDL] -. implements .-> PORTS
  ESP[Firmware adapters / HID or sync + NVS + BSP] -. implements .-> PORTS
  ENTRY[Composition root per target] --> UI
  ENTRY --> APP
  ENTRY --> HOST
  ENTRY --> ESP
```

Two independent composition roots: each build includes only its target's adapters. `core` includes no vendor/RTOS headers. `application` operates on ports/core models, not LVGL/SDL/ESP-IDF. `ui` uses use cases and snapshots; never calls BLE or PMIC directly. Adapters implement ports without defining scoring or eligibility rules. A single state owner serializes events and provides immutable snapshots to UI.

### 4.1 Modules and invariants

| Module              | Contents                                                                                     | Invariant                                                     |
| ------------------- | -------------------------------------------------------------------------------------------- | ------------------------------------------------------------- |
| `core`              | Action, ConnectionState, ControlState, events, reducer                                       | Deterministic, no I/O                                         |
| `application`       | RemoteController, pairing policy, dispatch, view state, locale preference                    | Side effects only through ports                               |
| `ports`             | IRemoteTransport, ISettingsStore, IClock, IDeviceFeedback, IDisplayPower                     | Platform-independent contracts                                |
| `ui`                | LVGL views, presenter, styles, assets, string lookup                                         | No direct adapter access                                      |
| `ui/i18n`           | Message keys, generated catalogs, locale-aware presenter helpers                             | No transport decisions; identical host and firmware resources |
| `targets/simulator` | SDL, configurable HID/sync mocks, in-memory settings, fake clock in tests                    | Real UI, simulated transport                                  |
| `targets/firmware`  | BSP, BLE HID, conditional GATT adapter, NVS, FreeRTOS, logging                               | ESP32 target only                                             |
| React adapter       | RemoteMode state, keyboard/native BLE mapping, context guard, dispatch, correction use cases | Same engine as manual actions                                 |

### 4.2 Suggested repository layout

Maintain a dedicated firmware repo and integrate React in its existing repo; do not move the whole app. If software factory requires monorepo, retain same package/app boundaries without duplicate core.

```text
padel-watch-remote/
├── docs/
│   ├── PRD.md
│   ├── ARCHITECTURE.md
│   ├── toolchain.md
│   ├── hardware-validation.md
│   ├── adr/
│   ├── design/ (reviewed UI specifications, tokens, mockups)
│   └── qa/
├── contracts/
│   ├── hid-v2.md
│   ├── hid-v2-fixtures.json
│   ├── sync-v3.schema.json (conditional)
│   ├── sync-v3-fixtures.json
│   ├── ble-framing-v1.md
│   └── ble-framing-v1-fixtures.json
├── src/
│   ├── core/
│   ├── application/
│   ├── ports/
│   └── ui/
│       ├── screens/
│       ├── components/
│       ├── presenter/
│       ├── theme/
│       ├── assets/fonts/
│       └── i18n/
│           ├── catalogs/{es-ES,en,pt-BR}.json
│           └── generated/
├── tools/i18n/
├── targets/
│   ├── simulator/
│   │   ├── CMakeLists.txt
│   │   ├── main.cpp
│   │   ├── adapters/
│   │   └── lv_conf.h (or version-specific defaults)
│   └── firmware/
│       ├── CMakeLists.txt
│       ├── sdkconfig.defaults
│       ├── partitions.csv (only if needed)
│       └── main/
│           ├── CMakeLists.txt
│           ├── idf_component.yml
│           ├── app_main.cpp
│           ├── adapters/
│           └── drivers/ (only integrations not provided by BSP)
├── tests/
│   ├── core/
│   ├── application/
│   ├── contracts/
│   ├── i18n/
│   └── simulator/
├── CMakeLists.txt (host/core)
├── CMakePresets.json
├── .github/workflows/
└── README.md
```

In React locate existing feature/use-case directories and introduce `remote-control` with mapper, lifecycle, context policy and tests. Version HID contract; copy fixture with version/hash or share package/artifact if infrastructure exists. No frontend dependency on C++.

## 5. Remote-control domain model

### 5.1 Conceptual types

```cpp
enum class Action { AddPointA, RemovePointA, AddPointB, RemovePointB };
enum class TransportMode { None, Hid, Synchronized }; // effective channel, never Automatic
enum class ModePreference { Automatic, Hid, Synchronized };
enum class SyncState { Unavailable, Connecting, Fresh, Stale };
enum class LinkState { Disconnected, Pairing, Connecting, Connected, Error };
enum class ArmState { Disarmed, Armed };
enum class DisplayState { Bright, Dimmed, Asleep };
enum class CommandState { Idle, Processing, AwaitingConfirmation, Resolving, Uncertain };
enum class SendOutcome { LocallySubmitted, NotSent, Uncertain };
struct RemoteState {
    LinkState link;
    TransportMode mode;
    ModePreference preferredMode;
    SyncState sync;
    bool transportReady;   // HID encrypted/usable or authenticated sync session with fresh state
    ArmState arm;
    DisplayState display;
    bool wakeGestureInProgress;
    CommandState commandState;
    bool busy; // derived: HID report in flight or sync command not resolved
    bool batteryAvailable;
    unsigned batteryPercent; // meaningful only if available, 0..100
};
```

Connected in HID means usable profile, not React readiness. LocallySubmitted is stack acceptance only. In sync mode a separate immutable, bounded MatchSnapshot read model carries match/session ID, revision, canonical point display tokens, team names and stable slots, games/sets, set number, completed set summary, scoring situation, phase and allowed actions; no raw point-event history or rules. See §13.2. `busy` covers HID down/up or one unresolved sync command, including iPad confirmation. Locale affects presentation only. The synchronized UI accepts snapshots only from the active session and marks stale on loss/timeout. HID mode has no snapshot, even after switching from sync.

### 5.2 Ports (illustrative headers, not implementation)

```cpp
using AttemptId = uint64_t;
struct TransportEvent; // link, pairing, local send, snapshot, command status, ACK/NACK, fault
// Sync-specific session methods and immutable snapshot types extend the port,
// never expose ESP-IDF sockets or LVGL handles to application/core.
struct Settings;       // schemaVersion, brightness, dimBrightness, dimAfterSec, sleepAfterSec, locale, preferredMode

class IRemoteTransport {
public:
    virtual ~IRemoteTransport() = default;
    virtual void startPairing(uint32_t durationMs) = 0;
    virtual void cancelPairing() = 0;
    virtual void reconnectKnownHost() = 0;
    virtual void forgetHost() = 0;
    virtual void send(Action action, AttemptId id) = 0;
    // Results and state changes posted to application event queue.
};
class ISettingsStore {
public:
    virtual ~ISettingsStore() = default;
    virtual bool load(Settings& out) = 0;
    virtual bool save(const Settings& settings) = 0;
};
class IClock {
public:
    virtual ~IClock() = default;
    virtual uint64_t monotonicMs() const = 0;
};
class IDisplayPower {
public:
    virtual ~IDisplayPower() = default;
    virtual void apply(DisplayState state, unsigned brightnessPercent) = 0;
    // BSP adapter posts wake/input events; host adapter records power transitions.
};
class IDeviceFeedback {
public:
    virtual ~IDeviceFeedback() = default;
    virtual void localFeedback(SendOutcome outcome) = 0;
};
```

Transport posts correlated progress or terminal events with local ID and connection epoch; initial/status deadlines and confirmation lifetime are separate (§13.5); controller rejects stale events. HID adapter implements neutral release, bonding, timeout, report map and link-change cleanup. Sync adapter implements authenticated session, bounded parsing, heartbeat, snapshot events and correlated outcomes. See section 13. Partial transmission/timeout without certainty produces Uncertain, disarms and starts recovery. Controller never retries. Settings report explicit errors, retaining safe defaults. Define concrete enqueue/view-update interfaces in first increment without SDK handles in core.

### 5.3 State machine — orthogonal connection, arm, display and command states

Connection, display power, scoring authorization and in-flight operation are independent. `Dimmed` is a display state, not an arm state. Only `Bright + Armed + ready + no wake gesture + no unresolved operation` allows a scoring gesture (plus authoritative per-action eligibility in sync). Do not use a single combined `locked/asleep` flag.

```mermaid
stateDiagram-v2
    state Display {
        [*] --> Bright
        Bright --> Dimmed: inactivity 60 s / manual Dim
        Dimmed --> Bright: consume full wake gesture
        Dimmed --> Asleep: longer inactivity / disarm
        Asleep --> Bright: wake only, stay disarmed
    }
    state Authorization {
        [*] --> Disarmed
        Disarmed --> Armed: valid 900 ms hold + release + valid context
        Armed --> Disarmed: true sleep / safety event / manual lock
    }
    state Operation {
        [*] --> Idle
        Idle --> Processing: accepted local intent
        Processing --> AwaitingConfirmation: authority status
        Processing --> Idle: correlated terminal result
        AwaitingConfirmation --> Idle: correlated terminal result
        AwaitingConfirmation --> Resolving: status/link lost
        Processing --> Resolving: response deadline
        Resolving --> Idle: terminal result + fresh state
        Resolving --> Uncertain: cannot establish outcome
        Uncertain --> Idle: safe recovery / operator check
    }
```

| Event                                                                                                  | Guard                                                                                                         | Effect                                                                                                                                                                                                                                |
| ------------------------------------------------------------------------------------------------------ | ------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Boot                                                                                                   | Always                                                                                                        | Load/migrate settings v5; restore supported durable preferred mode or release default; bright/disarmed; establish/verify selected channel, never auto-arm                                                                             |
| StartPairing                                                                                           | No active bond, user confirmed                                                                                | Temporary 120 s window; disarm                                                                                                                                                                                                        |
| LinkReady                                                                                              | Authorized HID + neutral report, or authenticated sync + fresh snapshot                                       | Connected, disarmed                                                                                                                                                                                                                   |
| Arm                                                                                                    | Bright, connected, eligible context, no unresolved operation, valid 900 ms hold released inside unlock target | Explicit arm; no scoring on unlock gesture                                                                                                                                                                                            |
| ActionRequested                                                                                        | Bright, armed, ready, not waking/busy, eligible                                                               | One intent; set processing/busy                                                                                                                                                                                                       |
| ActionRequested                                                                                        | Invalid guard                                                                                                 | No emission; appropriate feedback                                                                                                                                                                                                     |
| SendCompleted (HID)                                                                                    | Current ID and epoch                                                                                          | Clear busy, local transmission feedback only                                                                                                                                                                                          |
| CommandStatus (sync)                                                                                   | Current ID/session/match, non-terminal                                                                        | Set processing/awaiting confirmation; no score mutation; preserve command ID                                                                                                                                                          |
| ACK/NACK (sync)                                                                                        | Current ID/session/match, validated terminal result                                                           | Clear busy when reconciled, render fresh snapshot or localized rejection                                                                                                                                                              |
| Response/status failure                                                                                | Current command                                                                                               | Resolve by status query; if uncertain, disarm and recover, no automatic resend                                                                                                                                                        |
| Dim timer/manual Dim                                                                                   | Bright, serialized event                                                                                      | Set dimmed, cancel gesture, preserve existing arm state; manual Dim starts inactivity interval                                                                                                                                        |
| Wake from Dimmed                                                                                       | First touch or validated wake button                                                                          | Restore brightness, consume complete gesture incl. release, retain arm; do not score                                                                                                                                                  |
| True sleep                                                                                             | Longer idle threshold, no approved deferral                                                                   | Display off, disarm, cancel gesture; preserve pending command tracking while link retained                                                                                                                                            |
| Wake from Asleep                                                                                       | Wake event                                                                                                    | Bright/disarmed; consume gesture; require separate explicit rearm                                                                                                                                                                     |
| Manual lock / safety event                                                                             | Always                                                                                                        | Disarm and cancel gesture; finish neutral release if possible; never roll back an already-sent command locally                                                                                                                        |
| Disconnect                                                                                             | Always                                                                                                        | Disarm, invalidate epoch, mark unresolved result uncertain, try known-host recovery; do not resend                                                                                                                                    |
| ForgetHost                                                                                             | Confirmed                                                                                                     | Disconnect, remove bond, reset safe state                                                                                                                                                                                             |
| LocaleChanged                                                                                          | Valid selected locale                                                                                         | Disarm, cancel gesture, finish neutral release or mark uncertainty as needed; persist and refresh                                                                                                                                     |
| RequestModeChange(targetPreference)                                                                    | Confirmed different available option; no competing switch                                                     | Disarm/cancel gestures; suspend scoring; reconcile old operation; enter Switching or AwaitingOperatorVerification if uncertain; do not activate target yet                                                                            |
| `AutomaticDiscoveryStarted`, `NativeSessionValidated`, `AutomaticDiscoveryExpired`, `HidOfferAccepted` | Automatic, disarmed startup/setup, current epoch, no unresolved prior command                                 | Select verified effective route or no route; never modify saved Automatic or arm                                                                                                                                                      |
| `NativeSessionInvalidated`, `BlePermissionChanged`                                                     | Current session/attempt                                                                                       | Revoke readiness, disarm, reconcile uncertainty; no automatic route change                                                                                                                                                            |
| ModeSwitchVerificationConfirmed / Cancelled                                                            | Matching current switch attempt/context; verification dialog open                                             | Confirm records operator check and continues only after old-channel fencing; Cancel clears requested switch, preserves prior preference and unresolved uncertainty, stays disarmed                                                    |
| ModeSwitchSaveFailed                                                                                   | Current attempt; old channel fenced, target context was verified before save, settings commit failed          | Enter `SaveFailed`, retain target and durable preference, display full-screen `settings.save_failed`; stay disarmed, no automatic retry                                                                                               |
| ModeSwitchSaveRetryRequested                                                                           | Current `SaveFailed` attempt, valid verified target context, no write in flight                               | Enter `SavingPreference`; repeat only the atomic settings save for the same target; do not rerun transport or verification steps                                                                                                      |
| ModeSwitchCompleted / Failed                                                                           | Current attempt; completion requires old channel fenced, new context verified and durable preference saved    | Completion publishes selected mode once, stays disarmed; pre-save transport/verification failure blocks scoring, retains last durable preference and uses separate explicit recovery; persistence failures use `ModeSwitchSaveFailed` |

Monotonic clock for timers. All input/timer events serialized. A press begun before a dim/sleep transition is cancelled (including release); a wake gesture does not become a click after brightness returns, including multi-touch and LVGL synthesized events. No arm or operation state persisted across reboot. Incoming frames update the view model without resetting inactivity or waking the display. Manual safety lock remains in settings, not the primary footer. The true-sleep policy is display-off, not necessarily MCU sleep; never enter deep sleep during a live session. Normal dim/wake requires no hold-to-unlock. For a disarmed watch use the locked-footer 900 ms gesture defined in §10.5; no direct single-tap arm. An already disarmed watch remains disarmed.

Link/session state retains pairing/connecting/connected/error and restricted reconnection. Sync stale/loss disables actions and requires fresh snapshot plus explicit rearm. Mode switch always disarms, invalidates old epoch and snapshot when the old channel is fenced, and requires explicit rearm. Mode transition states are orthogonal to display/arm/operation; see §13.4. In-memory effective mode, pending target, verification and readiness are never persisted; only the last successful preferred mode is durable. For sync, command state, freshness and per-action eligibility are independent of display power. A dimmed watch that loses the link wakes disarmed. See §8.3 and §13.5 for deadlines and pending behavior.

## 6. HID v2 integration contract

### 6.1 Proposed normative mapping

Proposed four-action mapping (freeze after WP-00 collision/layout testing). A/B additions keep previous usages. Q/W are new, unmodified keyboard keys for removal; U (legacy global Undo) is retired for watch integration, never reinterpreted as a team-specific correction. Existing manual global Undo may remain in React. Coordinate React and firmware release; HID has no protocol handshake, so explicitly validate versions and show mapping in React before enable.

| Semantic action  | C++ enum       | Usage page | HID usage (hex) | DOM `event.code` |
| ---------------- | -------------- | ---------- | --------------- | ---------------- |
| `ADD_POINT_A`    | `AddPointA`    | 0x07       | 0x04            | `KeyA`           |
| `REMOVE_POINT_A` | `RemovePointA` | 0x07       | 0x14            | `KeyQ`           |
| `ADD_POINT_B`    | `AddPointB`    | 0x07       | 0x05            | `KeyB`           |
| `REMOVE_POINT_B` | `RemovePointB` | 0x07       | 0x1A            | `KeyW`           |

Use BLE HID keyboard-compatible report descriptor (HID over GATT). Adapt Espressif example report map; do not send ASCII over arbitrary GATT. Proposed eight-byte boot keyboard payload: modifiers=0, reserved=0, first key=usage, remaining keys=0. Release is all zeros. Report ID/API encapsulation depends on descriptor/SDK; confirm in iPad spike.

```text
ADD_POINT_A:    00 00 04 00 00 00 00 00
REMOVE_POINT_A: 00 00 14 00 00 00 00 00
ADD_POINT_B:    00 00 05 00 00 00 00 00
REMOVE_POINT_B: 00 00 1A 00 00 00 00 00
Release (all):  00 00 00 00 00 00 00 00
```

No modifiers, auto-repeat, system shortcuts or macros. Serialize one in-flight down/up pair; reject while busy with localized Wait feedback; no persistent queue or ambiguous replay. Calibrate down/up interval on real iPad (proposed 30–50 ms), no blocking LVGL loop. Guarantee release when link permits; neutral report before readiness after reconnect; locale independent. HID does not encode match ID or revision; PWA context guards and operator verification (native sync: opt-in too) are mandatory, not equivalent to authenticated sync.

### 6.2 Pairing security

- Advertise `Padel Remote-XXXX`; one authorized host at a time in MVP. Name is locale-independent for predictable pairing.
- Explicit new-bond window, default 120 s. Existing host must be removed with confirmation before accepting another. Use filtering/allowlist where supported and validate in application/stack.
- Encrypted link and bonding. Prefer LE Secure Connections and authenticated method (passkey/numeric comparison) if supported by IO/report profile and iPad; test actual UX. If only Just Works is feasible, document lack of first-pairing MITM protection and require controlled window. Never silently degrade.
- Disable open pairing advertisements outside window; known-host reconnect may use restricted advertising. Keep credentials/identity out of release logs, including passkeys and full addresses.
- `forgetHost` removes stack/NVS bond using API and instructs forgetting device on iPad; never erase all NVS or reset locale as side effect.

HID is a global external keyboard: iPad may send keys to other focused apps. DOM has no reliable originating-keyboard identity and HID v2 has no app-readiness handshake. Mitigate with the watch-side arm/hold, event guards in the PWA (repeat, IME, dialogs, focus) and user-chosen keys; the PWA has no per-match opt-in (PBW-117). Do not claim browser command authentication or absolute isolation. If essential, block distribution and prioritize authenticated synchronization.

### 6.3 Nominal sequence

```mermaid
sequenceDiagram
    actor U as Player
    participant W as Watch UI/Core
    participant H as HID adapter
    participant I as iPadOS
    participant R as React adapter
    participant E as Existing engine
    U->>W: Press and release A
    W->>W: Armed + HID-ready guard
    W->>H: send(AddPointA, localAttemptId)
    H->>I: Keyboard report key down
    I->>R: keydown KeyA
    R->>R: Check remote mode and context
    R->>E: Existing Team A point command
    E-->>R: Updated state / rejection
    H->>I: Neutral report key up
    H-->>W: Local send result
    W-->>U: Command sent (not confirmation)
```

Engine result does not cross HID; ordering of DOM processing and local feedback is not guaranteed. No business ACK when React unavailable. On error, operator checks iPad and corrects manually.

## 7. React integration (no rule duplication)

### 7.1 Mandatory discovery

Identify state manager, add/undo and team-specific removal functions, eligibility by phase, match routes/components, dialog handling, persistence, tests, existing shortcuts, offline support and localization conventions. Map `action -> use case -> store -> view` and record decisions in React repo. Test `KeyboardEvent.code` with physical keyboard on actual iPad including keyboard layouts. Fallback to `event.key` only after evidence and contract update. Preserve app's original scoring rules and unrelated UI; extend correction use cases as required.

### 7.2 Adapter contract (illustrative TypeScript)

```ts
type RemoteAction = 'ADD_POINT_A' | 'REMOVE_POINT_A' | 'ADD_POINT_B' | 'REMOVE_POINT_B';

const byCode: Readonly<Record<string, RemoteAction | undefined>> = {
  KeyA: 'ADD_POINT_A',
  KeyQ: 'REMOVE_POINT_A',
  KeyB: 'ADD_POINT_B',
  KeyW: 'REMOVE_POINT_B'
};

interface RemoteInputContext {
  enabled: boolean;
  mode: 'hid' | 'sync';
  activeMatchId: string | null;
  isScoreScreenActive: boolean;
  isDialogOpen: boolean;
  canDispatch(action: RemoteAction): boolean;
  dispatch(action: RemoteAction): void;
}
```

Illustrative handler (adapt to actual lifecycle and conventions):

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

  const elements = event
    .composedPath()
    .filter((node): node is HTMLElement => node instanceof HTMLElement);
  if (
    elements.some(
      (el) =>
        el.isContentEditable ||
        el.matches(
          'input,textarea,select,[role="textbox"],[role="combobox"],' + '[data-remote-input-ignore]'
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

`canDispatch` consults current engine/state, never reimplements rules. Validate `document.hasFocus()` in real Safari/PWA; adjust with evidence while maintaining foreground requirement. `event.isTrusted` is not hardware authentication; tests may synthesize events. Window listener is installed only in eligible context and removed on cleanup. Avoid stale closures with compatible refs/rebinding, no React 19 hook requirement. Test StrictMode and match changes. On visibilitychange, pagehide, actual document blur or navigation, disable remote mode per PRD; distinguish input focus from document focus loss. Never install global handler on login/settings.

PWA (PBW-117): no RemoteMode and no enable UI; the existing Remote Controller path and configuration screen are used, with user-configurable bindings (default A/Q/B/W by `event.code`) and the guards from PBW-134. Native sync only: RemoteMode is ephemeral per match ID/document; never persist enabled=true in localStorage. No fake connected-watch indicator. Manual and remote buttons use same transactional path; avoid dispatch based on stale snapshots (functional state update where appropriate). Independent commands must not overwrite each other due to stale closures.

For I18N-06, add new labels, instructions, errors and accessible names to existing React translation resources. If no i18n infrastructure exists, implement minimal scoped catalog using app conventions after discovery; avoid an unrelated app-wide migration. Existing app locale is independent; do not attempt to sync it via HID. Action identifiers and guards remain unchanged.

### 7.3 Offline operation

PWA HID does not alter hosting. Capacitor bundles the same React client assets and uses native CoreBluetooth central transport, not browser Web Bluetooth. Validate offline preparation, cached/authenticated match context and durable scoring for both distributions; any existing backend/auth dependency is a separate blocker. Test with Wi-Fi/data disabled and Bluetooth enabled. Keep iPad scoring screen foreground and awake; no background/locked-iPad reception promise.

### 7.4 Transactional team-specific correction

Discovery (CORR-01) is mandatory: inventory actual point history, event IDs, original configuration, rule changes, server rotation, tie-break and completion semantics, persistence and any downstream side effects. Do not assume an undo stack of snapshots is sufficient. If the app cannot reconstruct a match, design an explicit migration or correction implementation in the existing scoring domain and seek approval for legacy-match limitations. Do not silently implement global Undo as removal.

Proposed domain flow (not executable production code):

```text
handle(action, currentMatch, optionalExpectedRevision):
  serialize with manual and other remote mutations
  check active/correctable match, context, mode and revision
  if add: prepare candidate via existing scoring use case (no commit before any required confirmation)
  if remove:
    find latest eligible scoring event for selected stable team ID
    if none: reject NO_ELIGIBLE_POINT (no mutation)
    build candidate history without that one event; retain other event IDs/order
    replay using existing scoring engine and effective match configuration
    if replay invalidates later events or violates finalization policy: reject
    validate candidate score, game/set history, serving and match status
  if confirmation is required: stage proposal without mutation and release mutation lock
    report AWAITING_CONFIRMATION; on approval reacquire lock and revalidate original context/revision
    reject obsolete proposal; never hold mutation lock while user decides
  commit candidate history + derived state + revision atomically (or rollback)
  publish committed state and result; existing React persistence is authority
```

Event replay may change which team served or whether later events are admissible; preserve only semantically valid events and reject if any would need to be discarded/reassigned without an approved rule. No silent loss of other points. Corrections can reopen games/sets/finished matches where allowed; don't infer eligibility from current points. Ordinary valid corrections need one tap; if engine requires confirmation for an irreversible finalization workflow, do not commit before approval in React, send explicit AWAITING_CONFIRMATION status with correlation and reason (§13.5), keep pending or reject with localized reason, and never report success early. Define transactional guarantees for actual storage/backend, not just UI state. All four manual and remote actions use the same domain path; existing global Undo remains separate. Unit tests cover both directions, cross-game/set/tie-break/completion, no point, invalid replay, persistence rollback, reload, mixed manual/remote race and existing scoring regression. This is a new domain capability and potential blocker, not just an LVGL change.

## 8. Firmware — execution, concurrency and power

### 8.1 Composition root and boot

1. Initialize logging, storage and settings; recover safe defaults for invalid config without automatically deleting bonds. Resolve locale before first screen.
2. Initialize BSP/PMIC, display, touch and LVGL per vendor example.
3. Create event queue, controller, UI/catalog/font bindings and adapters; present safe state.
4. Initialize only selected transport; for HID recover authorized bond, for sync establish authenticated GATT session. No automatic transport fallback.
5. Enter loop/event tasks; no commands until explicit arm.
6. Severe failure: stay disarmed, local diagnostic if UI available and serial cause; allow USB recovery.

### 8.2 Concurrency

- A task/event-loop owns controller state; BLE, touch and timer callbacks only post typed events. Never manipulate LVGL from BLE callback.
- LVGL ownership per BSP (port lock or dedicated task). Update view through queue/snapshot in allowed context. No LVGL lock while waiting for BLE, no mutex held across external callbacks.
- Nonblocking UI; down/up via transport timer/events. Local IDs and connection epoch invalidate late completions.
- Bounded queues; critical disconnect/error delivered under pressure (priority channel or atomic flag observed by owner). Action overflow rejects with feedback, never replays. Size/instrument during E3.
- Log watchdog, free heap and stack high-water mark; debug stack/heap protection. Reconnect loop uses backoff.
- Locale change handled by same owner; cancel ongoing touch, disarm before rebuilding view. If report is in flight, finish neutral release or enter uncertainty/recovery, never repeat command. LVGL refresh runs only in its owning context; persistence must not block touch or BLE callback.

### 8.3 Reconnection and power

For HID, proposed restricted advertising with bounded 1, 2, 4, 8 s backoff. iPad is BLE central; peripheral cannot force connection, only advertise/accept authorized host. Do not assume peripheral initiates connection. Mark connected only once HID usable and neutralized. 120 s applies to new pairing, not necessarily known-host restricted advertising. Measure NFR-03 with real availability.

Proposed initial brightness 60%, dim brightness 15%, dim after 60 s inactivity, true sleep after 300 s total inactivity. All proposed defaults except the requested semantic split; validate on hardware and make thresholds/levels configurable within BSP-safe limits. `dimAfterSec < sleepAfterSec` when sleep is enabled; `dimBrightnessPercent < brightnessPercent`. Manual Dim enters Dimmed without disarm and starts the inactivity interval; true sleep threshold measured from last deliberate interaction/manual Dim. Wake from dim consumes full touch without rearm; true sleep disarms and requires a separate 900 ms hold-to-unlock after wake. Ignore incoming snapshots/heartbeat for idle timing. On input/timer tie, serialized reducer decides once; never emit from a cancelled gesture. Implement brightness/display-off via a BSP-backed display port; host fake records transitions. Wake input capability in display-off must be verified; use supported physical wake if touch unavailable. No deep sleep during match/armed/live pending command; preserve link in display-off where feasible, otherwise report loss and require safe reconnect. Proposed automatic sleep deferral during explicit iPad confirmation; continue dimming and status/heartbeat, do not suspend the protocol. Terminal or uncertain outcome releases deferral; if already past sleep deadline, disarm/turn off per safe policy. Manual sleep or fault may disarm while command remains pending; no local cancellation/auto-retry. Light sleep/power saving depend on PMIC/stack; measure. Low battery warning proposed ≤15% if reliable telemetry. No point at boot/wake.

## 9. Persistence, versioning and operational security

| Data                                                                                                         | Location                          | Policy                                                                                                                               |
| ------------------------------------------------------------------------------------------------------------ | --------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------ |
| `schemaVersion`, bright/dim brightness, dim/sleep timers, locale, `preferredMode`                            | App NVS namespace                 | Safe defaults/range validation; write confirmed settings and last successful mode only                                               |
| Effective mode, requested target, switch attempt/verification, transport readiness, pending save/retry state | RAM only                          | Reconstruct on boot from validated preferredMode; never restore in-flight switch, failed-save screen or authorization                |
| Bond keys/host                                                                                               | BLE stack / appropriate namespace | Do not duplicate in logs/files; remove through bonding API                                                                           |
| Armed, link, attempt, display state, pending operation                                                       | RAM                               | Safe reset, never restore transmission                                                                                               |
| Score/history                                                                                                | Existing React application        | Only bounded read-only snapshot including completed set summaries in watch RAM in sync mode; no raw point history or score persisted |
| Logs                                                                                                         | Serial/local debug                | No secrets/personal data; no flash write per tap                                                                                     |

Settings schema v5 retains valid display/locale fields and stable `preferredMode` strings (`AUTOMATIC`, `SYNCHRONIZED`, `HID`); fresh dual-capable installs default to AUTOMATIC, HID-only to HID. Preserve valid v4 manual choice exactly; v1–v3 missing preference uses supported release default. For v1/v2 retain existing migration: legacy valid displayTimeoutSec becomes dimAfterSec; sleepAfterSec defaults to max(300, dimAfterSec + 60) within bounds, otherwise safe pair; dim brightness defaults to 15% or lower than active level. Preserve valid brightness, locale and BLE bonds. Atomic migration; failed write reports error, keeps safe RAM defaults, never restores armed state. Invalid/unsupported preference defaults to supported release preference, never due to transient outage. Persist preference only after successful verified explicit selection (Automatic persists as AUTOMATIC, not resolved channel). Keep effective channel, discovery attempt, session, command and authorization RAM-only. Save failure follows §10.5/13.4 persistence-only Retry and retains last durable preference; no automatic rollback. Reboot starts disarmed, fresh setup and verification, no command replay. Corrupt config never erases bonds for convenience; secure boot, flash encryption, commercial OTA outside MVP; never program irreversible eFuses on prototype or publish flash dumps containing credentials.

## 10. Desktop simulator and emulation

### 10.1 Simulator-first approach

```mermaid
flowchart LR
    SRC[Core + Application + LVGL UI + locale assets] --> SIM[Host build / SDL2]
    SRC --> FW[ESP-IDF build]
    SIM --> MOCK[HID/sync MockTransport + fake settings]
    FW --> HID[Selected transport + BSP + NVS]
    MOCK --> LOG[Event log / test fixture]
    HID --> IPAD[Real iPad]
```

Use `lvgl/lv_port_pc_vscode` as SDL/LVGL initialization reference, not whole demo architecture. Portrait window 410 × 502, mouse input, diagnostic controls outside production UI (CLI, simulator shortcuts/dev panel). Simulate disconnected, pairing success/failure, connected, disconnect during send, reject before send, ambiguous send, battery unavailable/low and time advance. Record intents/results for assertions; provide authoritative snapshot fixtures in synchronized simulator mode, never fictional score in HID UI. Simulate ACK/NACK, full snapshot tags/history/names, waiting for iPad confirmation beyond initial timeout, status queries, decline/cancel/expiry, stale revisions, delayed/out-of-order frames, old match, manual iPad edits, resync and mode switching. Fake monotonic clock and display adapter exercise 60 s dim, wake-only tap and true sleep/disarm, timer races, pending commands and reconnection while dimmed. Add locale change, invalid saved locale and persistence failure controls. Use memory settings in deterministic tests; optional local file adapter may support manual restart persistence tests, separate from production NVS.

React integration tested with contract fixture and keyboard browser events. Optional simultaneous simulator/app connection via dev-only loopback WebSocket bridge, sending Action to guarded dispatch. Not required: mock and browser tests cover boundaries. If built, bind loopback, never expose on LAN/production, disable in release. Not evidence of physical HID path.

### 10.2 Reference commands (to implement in repo)

```sh
brew install cmake make sdl2
# clone new repo and pinned submodules/dependencies
cmake --preset host-debug
cmake --build --preset host-debug
ctest --preset host-debug --output-on-failure
# run padel-watch-sim binary as documented in project README
```

Bootstrap agent creates host-debug configure/build/test presets and documents executable path. Commands specify developer experience; not executed while preparing documents.

Firmware after activating pinned SDK:

```sh
cd targets/firmware
idf.py set-target esp32s3
idf.py build
# only with actual device and identified serial port:
idf.py -p /dev/cu.usbmodemXXXX flash monitor
```

Validate flash layout, bootloader, offsets and vendor recovery image before writing. Never automatically erase-flash. Preserve factory recovery/version. `set-target` can recreate sdkconfig; version defaults. Do not invent actual USB port.

### 10.3 esp-emu and Wokwi

- Espressif esp-emu documents ESP32-S3, selected peripherals, Linux x86_64/arm64 and macOS arm64, virtual BLE. Evaluate minimal firmware/selected stack with compatible SDK supporting `idf.py esp-emu` or standalone equivalent. Does not emulate complete Waveshare board; use test target without real BSP if needed.
- Intel Mac: supported Linux environment for optional experiment or SDL only; do not assume native esp-emu.
- Wokwi for GPIO/timers/peripherals according to version matrix; verify effective BLE support before use (capabilities evolve). Not MVP dependency.
- Simulation never proves RF, battery runtime, physical touch, PMIC integration or real iPad pairing; all remain G4.

### 10.4 Design-agent handoff and simulator UI

Review `docs/design/` before production LVGL implementation. The supplied [prototype](./design/prototype-v1.3.webp) is the product-owner-approved stacked main-screen layout: stacked purple/orange cards, A/B badges, score and set/game columns, connection/battery header; replace primary Lock/Bloquear footer with Dim/Atenuar. Retain manual safety lock in settings and distinct true sleep unlock. Review additional scoring tags, history and confirmation/error states not shown in prototype; no claim that unseen screens are approved. The product owner explicitly waives the three-concept comparison in v1.4; do not produce alternative layouts as a gate. Refine the approved stacked variants and deliver rationale, high-fidelity screens for both modes and locales, component/state specification, machine-readable design tokens, icons/fonts with licenses, interaction flows, screenshot fixtures and LVGL mapping. Use the same `TeamControlCard`/`TeamScoreCard` controls in shared presenter: independent `lv_button` children in flex/grid, no card-level command, `LV_EVENT_CLICKED` or explicit press/release gesture policy validated against pinned LVGL version, pressed/disabled styles, cancel outside target, no long-press repeat. Maintain safe rounded-corner area, no scrolling main screen, large plus and minus targets (PRD proposals), text and color for team identity. Avoid expensive effects. Actual pixel geometry, palette, footer variant and secondary-screen details are design handoff outputs within the approved layout. Synchronized view renders strings and allowed actions from the snapshot; remote-only omits score slots entirely and expands targets, does not show static +1. HID cannot disable minus based on history. Keep processing/awaiting-confirmation/rejected/stale/mode, dimmed/asleep, complete score metadata and all locale keys accessible in fixture runner. Bind current set, team name, games/sets, situation and history directly from projection; no local match calculation. Use `lv_label` and explicit show/hide containers for tags, compact column headers, localized feedback and history view. Main screen does not scroll. Design-only prototype may fake data if explicitly labeled; production LVGL and tests must use the shared presenter. Product review gates WP-04 production UI, not technical spikes.

### 10.5 Approved layout and Settings presentation contracts (v1.7)

Implement both main-screen variants using stacked cards. Alternative concept exploration is waived (ADR-012 and ADR-016). Keep the original prototype asset as a historical visual reference; its `Bloquear` button is not the final armed footer. When armed render `control.dim` + `settings.title`; when bright/disarmed render `control.hold_to_unlock` + Settings, with `control.locked` state and disabled +/−. Allocate one-line width for the hold label in all locales, using a compact labeled Settings icon if necessary; no clipped critical text. Use shared LVGL widgets, not a separate simulator UI.

**Hold gesture implementation.** `kUnlockHoldMs = 900` (monotonic milliseconds, not a configurable preference). The controller owns `UnlockPressStarted(pointerId, time)`, cancellation, release and validation; LVGL adapter posts events and renders progress. On press inside the unlock-action target while bright/disarmed, track the specific pointer and start time; do not arm or send at press or merely at timer expiry. Release inside the same target at elapsed >=900 ms rearms only after revalidating transport/context, fresh snapshot if sync, no unresolved operation and any operator verification. Early release, leave, second pointer, lost link, invalidation, navigation, dim/sleep transition or wake gesture cancels; no long-press repeat, synthesized click or scoring action. Guard reducer from duplicate release. Release after valid hold consumes the gesture; separate next tap may score. Use fake monotonic clock fixtures at 899, 900 and >900 ms, including race with timer/link. Normal dim/wake does not change arm status. Settings opening disarms; the return screen is locked, and explicit hold is required before scoring. The Settings safety-lock action remains available.

**Settings navigation.** Shared `SettingsScreen` includes `ControlModeScreen` row (`settings.mode`) and `SetHistoryScreen` row (`match.set_history`, synchronized only). Mode screen displays one current saved preference, three localized exclusive preferences, a separate effective connection indicator, availability, confirmation and switching/failure/uncertainty messages. Use `settings.mode_automatic`, its hint, `settings.mode_effective`, and transport-specific hints; Automatic discovery uses §13.3 and `connection.discovering_native`, `connection.native_instructions`, `connection.native_not_found`, `connection.use_remote_only`, `connection.verify_pwa`, `connection.native_available`, `connection.no_active_connection`. Native iPad connection screen uses select/scan, permission, Bluetooth off, authentication and recovery keys. Never show native available unless a validated compatible session is available; if a late native handshake is seen, do not switch while playing, use `connection.switch_required` only when actionable. Use LVGL list/radio-style selection (labels/check icons or checked state), confirmation dialog and read-only presenter for effective mode; never bind a toggle directly to transport send. Back/Cancel and same selection do not change transport. On confirmed change dispatch `RequestModeChange(targetPreference)` to core; reject unavailable choice with `settings.mode_unavailable`. See §13.4 for transitions. Keep selection separate from readiness: only one authorized transport active; selection of a mode never implicitly arms. Persist the last successful preferred mode using settings schema v5 (§9); effective mode and pending selection live only in RAM. Cold boot restores a supported preference or the release default (Automatic for dual-capable firmware, otherwise HID). No wire change. For unresolved outcomes, show a blocking LVGL dialog titled `settings.mode_switch_uncertain` with `common.cancel` and `common.confirm`; Cancel/Back aborts the proposed switch and preserves uncertainty, Confirm records that the operator checked/corrected the iPad score, not an ACK. Keep controls disarmed, require old-channel fencing, and invalidate verification on attempt/target/context change. See §13.4. A temporary outage does not make the feature permanently unavailable; failed switching does not silently activate fallback. A HID-only build exposes the selector with Automatic and sync disabled. React's opt-in is ephemeral and separate.

**Mode preference save failure screen (approved v1.6).** After old-channel fencing and verified new context, a failed mode preference commit displays a dedicated full-screen LVGL view (`ModePreferenceSaveFailedScreen`, proposed component name), not a toast, banner or short message. Use `settings.save_failed` as the title (es-ES: “No se pudo guardar”) and `common.retry` as the primary button (es-ES: “Reintentar”). Hide/disable scoreboard actions; keep the target context and switch attempt in RAM. The button dispatches `ModeSwitchSaveRetryRequested` only, with pressed/disabled state while the write is in flight. A repeated failure restores the same full-screen view; success completes the switch once and returns to the main screen disarmed. Do not automatically dismiss, retry, reconnect or rerun the switch. If the target context becomes invalid, block completion/arming and require separate context recovery/revalidation or explicit safe abandonment and fresh mode selection; do not treat Retry as a reconnect button. Use existing localized strings (no new catalog keys). Provide full-screen fixtures in all three locales, including repeated failure and saving-in-progress (Retry disabled); actual LVGL geometry follows the approved design handoff. This screen is distinct from ordinary mode-switch failure, and does not change general locale/brightness save-failure policy.

**Set history.** From Settings open a read-only screen with localized title, bounded scrollable ordered completed set rows using `match.set_result` and optional `match.tiebreak_result`, and Back to Settings. Fresh empty history uses `match.no_history`, stale/missing/unvalidated history uses only `sync.stale` (es-ES: “Marcador sin actualizar”; en: “Score out of date”; pt-BR: “Placar desatualizado”) and hides stale rows until a valid fresh snapshot (not false empty). Do not use `match.unknown_score` or `common.unavailable` for this state; confirmed no active match follows existing no-match flow. Render from immutable validated snapshot, replace on each new authoritative state, clear on match/session change and hide entirely in HID. No score input, history mutation or local reconstruction. Main scoreboard remains non-scrolling. Navigation must not arm or issue commands.

**Name rendering.** Use existing nullable `teams.name`, no new protocol field. Validate/trim/sanitize at authority and parser boundary. Preserve full bounded string in snapshot and stable slot for commands. On score card, reserve fixed badge and sets/games columns; measure available name width in the actual font and apply single-line trailing ellipsis `…` using LVGL label long mode only if it meets safe UTF-8/grapheme and layout requirements; otherwise implement a bounded UTF-8/grapheme-safe prefix fitting with ellipsis. Around 14 characters is a design estimate, not the wire limit or truncation algorithm. Never wrap, marquee, shrink score controls or split combining sequences. Fall back to local A/B when missing/unsupported; use grammar-neutral translated action templates, not raw string concatenation. Assert glyph coverage for ellipsis and sample accented names; keep actual name intact outside compact label.

**Session code, capability and startup UI.** The session-code screen uses `connection.session_code_title` and `connection.session_code_hint` for a proposed watch-displays/iPad-enters one-time code flow; use `connection.session_code_enter_hint` if G0 chooses the inverse. The value is data, never logged/persisted, and UI supports expiry/cancel/retry and guards while unauthenticated. Authentication topology/direction and code lifetime are G0 decisions, not assumed by the presenter. Use `common.unavailable` for optional unconfirmed hardware functionality; disabled row or omit. Settings uses `settings.percent` for brightness/dim values and reserves `battery.percent` for battery. Remove `settings.sound` from production keys and UI; audio is FUT only. `startup.failed` and `startup.hardware_error_code` format a bounded, non-secret local diagnostic code when display works; no scoring on fatal initialization failure; serial diagnostic fallback if display is unusable. Never expose a credential or stack trace as diagnostic code.

## 11. Tests and traceability

### 11.1 Test pyramid

| Level                 | Tools                                         | Goal                                                                   |
| --------------------- | --------------------------------------------- | ---------------------------------------------------------------------- |
| Core unit             | Catch2/CTest                                  | Reducer, guards, timers, lifecycle, defaults                           |
| Adapter/contract unit | Host C++ + Vitest or existing stack           | HID mapping/reports, DOM filters, actions, failure behavior            |
| Component/UI          | LVGL host and RTL when available              | States, touch, texts, opt-in and regressions in all locales            |
| Integration           | Mock queue, browser Playwright, ESP-IDF build | Boundaries and integration without hardware                            |
| HIL/manual            | ESP32 + actual iPad                           | Pairing, HID, sleep, RF, latency, runtime, drivers and glyph rendering |

Playwright WebKit is not actual iPadOS Safari. Synthetic DOM events do not prove BLE. Hardware report includes video/log where useful, board revision, firmware commit, iPadOS, Safari/PWA, brightness and battery configuration.

### 11.2 Minimum test matrix

| Test ID | Scenario                                                                                                                                                                                                                                                                                                                                                                                       | PRD requirements                   | Environment                                         |
| ------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------- | --------------------------------------------------- |
| T-01    | Real A/B/Q/W keyboard, layouts, Safari/PWA                                                                                                                                                                                                                                                                                                                                                     | REACT-01, NFR-09                   | iPad + conventional keyboard                        |
| T-02    | Manual/remote parity; game/set/tie-break/completion                                                                                                                                                                                                                                                                                                                                            | REACT-02/09                        | React integration                                   |
| T-03    | PWA: configured keys, guards (repeat/IME/dialog/focus), reload and match change keep config and never double-score. Native sync: remote off/on, reload, match change                                                                                                                                                                                                                           |
| T-04    | Input/IME/modal/modifiers/hidden/repeat                                                                                                                                                                                                                                                                                                                                                        | REACT-04/05/06                     | React unit/E2E + iPad                               |
| T-05    | StrictMode, unmount, stale closure, distinct commands                                                                                                                                                                                                                                                                                                                                          | REACT-05/06                        | React integration                                   |
| T-06    | Manual after disconnect and offline match                                                                                                                                                                                                                                                                                                                                                      | REACT-07/08, NFR-06                | iPad + watch                                        |
| T-07    | Safe boot, BSP error, version, settings                                                                                                                                                                                                                                                                                                                                                        | WATCH-01/12, NFR-11                | Mock + hardware                                     |
| T-08    | New pairing, timeout, cancel, unknown host                                                                                                                                                                                                                                                                                                                                                     | WATCH-02/04, NFR-09                | Mock + hardware                                     |
| T-09    | Bond after reboot, forget and restricted reconnect                                                                                                                                                                                                                                                                                                                                             | WATCH-03/09, NFR-03                | Mock + hardware                                     |
| T-10    | Tap, long press, drag cancel, multitouch, busy                                                                                                                                                                                                                                                                                                                                                 | WATCH-05/10, NFR-08                | SDL + hardware                                      |
| T-11    | Dim preserves arm, true sleep disarms, first complete touch does not emit                                                                                                                                                                                                                                                                                                                      | WATCH-06/11, DISP-01–03, NFR-08    | SDL + hardware                                      |
| T-12    | Disconnect before/during down/up, neutral, no replay                                                                                                                                                                                                                                                                                                                                           | WATCH-07, NFR-08                   | Mock + hardware                                     |
| T-13    | Local/ambiguous outcome, no fake ACK                                                                                                                                                                                                                                                                                                                                                           | WATCH-08                           | SDL + hardware                                      |
| T-14    | Resolution, legibility, navigation, battery                                                                                                                                                                                                                                                                                                                                                    | WATCH-10/11/12                     | SDL + hardware                                      |
| T-15    | Clean host build, mock, deterministic tests                                                                                                                                                                                                                                                                                                                                                    | SIM-01/02/03, NFR-07               | macOS/Linux CI                                      |
| T-16    | Contract fixtures and browser events                                                                                                                                                                                                                                                                                                                                                           | SIM-04, REACT-02/05                | CI                                                  |
| T-17    | Target build and documented recovery                                                                                                                                                                                                                                                                                                                                                           | SIM-05, NFR-07                     | CI + later actual flash                             |
| T-18    | 100 latency samples + 200 presses                                                                                                                                                                                                                                                                                                                                                              | NFR-01/02                          | Stable hardware                                     |
| T-19    | 3 h runtime, heap/stack, RF 5/10/20 m                                                                                                                                                                                                                                                                                                                                                          | NFR-04/05/11                       | Hardware/court                                      |
| T-20    | Physical review and protection instructions                                                                                                                                                                                                                                                                                                                                                    | NFR-10                             | Hardware                                            |
| T-21    | Catalog key equality, nonempty values, valid UTF-8 and placeholder parity; complete font glyph set                                                                                                                                                                                                                                                                                             | I18N-01/04                         | CI                                                  |
| T-22    | Default Spanish; runtime switch across all locales and states; no clipping or raw keys at 410 × 502                                                                                                                                                                                                                                                                                            | I18N-01/02/04/05, WATCH-10         | SDL screenshots + hardware smoke                    |
| T-23    | Saved locale restore, missing/corrupt locale, locale write failure, forget bond preserves locale; schema migration coverage belongs exclusively to T-50                                                                                                                                                                                                                                        | I18N-03/05, WATCH-09/12            | Core/mock + NVS hardware                            |
| T-24    | Locale switch while armed/busy, cancel gesture, neutral release, no replay; identical HID reports in all locales                                                                                                                                                                                                                                                                               | I18N-02/05, WATCH-05/06/07         | Core/contract/SDL + hardware                        |
| T-25    | New remote-mode React UI in three languages, identical A/B/Q/W across locales and correct eligibility                                                                                                                                                                                                                                                                                          | I18N-06, REACT-03/04/05            | React tests + iPad smoke                            |
| T-26    | All locale/font assets bundled, offline change, measure firmware size/free heap/rendering                                                                                                                                                                                                                                                                                                      | NFR-12, I18N-01/04                 | CI build + hardware                                 |
| T-27    | Independent A/B corrections, mixed order, no eligible event and manual parity                                                                                                                                                                                                                                                                                                                  | CORR-01/02/04/05, REACT-02/09      | Existing React engine tests                         |
| T-28    | Cross-game/set/tie-break/finished replay, serve/order, invalid replay and rollback/reload                                                                                                                                                                                                                                                                                                      | CORR-01/03/04/05                   | React domain/integration                            |
| T-29    | Four distinct HID usages and four watch controls; no global U or fake score                                                                                                                                                                                                                                                                                                                    | UI-01/03, WATCH-05/10, CORR-02     | Contract/SDL/iPad                                   |
| T-30    | Confirmed 0–0, join existing, watch add/remove and manual iPad edits match authoritative state                                                                                                                                                                                                                                                                                                 | SYNC-01/05/07                      | Mock + real selected topology                       |
| T-31    | ACK/NACK, lost ACK, duplicates, stale/wrong match, out-of-order snapshot, reconnect                                                                                                                                                                                                                                                                                                            | SYNC-02/03/07, NFR-14              | Protocol tests + real selected topology             |
| T-32    | Real iPad PWA HID and Capacitor GATT, authentication, permissions, offline with Wi-Fi/data off, coexistence/service caching and fallback decision                                                                                                                                                                                                                                              | SYNC-04, REACT-10                  | G0 spike + G4 hardware                              |
| T-33    | Settings mode selector (current/available/cancel), explicit mode switch, disable old channel, uncertain command, no double send; HID has no score                                                                                                                                                                                                                                              | SYNC-06, UI-01/04, WATCH-07        | Mock/React/real hardware                            |
| T-34    | Review approved stacked layout (alternatives waived), tokens, 410 × 502 all states in all locales, touch targets                                                                                                                                                                                                                                                                               | UI-02/03/04, I18N-04               | Design review + SDL + hardware                      |
| T-35    | Sync p95 both directions, 200 mixed actions, RF/power, faults                                                                                                                                                                                                                                                                                                                                  | NFR-13/14                          | Selected hardware/topology                          |
| T-36    | Complete projection: set 2 prototype, names/null/long names, all situations including advantage team and both tie-break types, ordered history, finished/no-match, correction reopens set                                                                                                                                                                                                      | SYNC-08, SYNC-01, UI-05            | React contract + SDL                                |
| T-37    | Confirmation pending >2 s, repeated status, approve commits once, decline/cancel/expiry no mutation, localized pending/reason                                                                                                                                                                                                                                                                  | SYNC-09, SYNC-02, I18N-07          | React + protocol + SDL                              |
| T-38    | Lost pending/terminal frames, status query, delayed duplicates, stale revision, modal context change, disconnect/reconnect, no retry                                                                                                                                                                                                                                                           | SYNC-10, SYNC-03, CORR-05          | Protocol + React integration                        |
| T-39    | All catalog keys/reason codes/confirmation types, unknown reason fallback, placeholders, dynamic name fallback, 410 × 502 all locales                                                                                                                                                                                                                                                          | I18N-07, UI-05, I18N-04            | CI + SDL + hardware smoke                           |
| T-40    | Fake clock: 60 s dim armed, first gesture incl. release no command, second scores; dim while disarmed; manual Dim; disconnect/timer/multitouch race                                                                                                                                                                                                                                            | DISP-01/03, WATCH-06               | Core + SDL + physical                               |
| T-41    | 300 s true sleep, wake disarmed, explicit 900 ms unlock; separate timer schema migration/invalid settings; pending confirmation across dim/sleep and no unsolicited wake                                                                                                                                                                                                                       | DISP-02/03, WATCH-11/12            | Core + SDL + NVS/physical                           |
| T-42    | Prototype comparison both modes: columns, A/B markers, Dim and locked-footer variants, no score or remote reason in HID; pending/long text/history via Settings accessibility                                                                                                                                                                                                                  | UI-05, I18N-07, UI-01/04           | Design review + SDL                                 |
| T-43    | Measure initial waiting status and post-approval update separately; no false timeout while human decides                                                                                                                                                                                                                                                                                       | SYNC-09/10, NFR-13                 | Real selected topology                              |
| T-44    | Settings mode selector: selected/same/cancel, HID-only disabled sync, confirmed switch, transient failure, uncertainty and no automatic fallback/replay; one active channel                                                                                                                                                                                                                    | SYNC-06, WATCH-12, UI-06           | Core + SDL + React + physical                       |
| T-45    | Fake-clock 899/900/>900 ms release, drag out, extra pointer, wake and disconnect mid-hold, no score; both footers and one-line text in all locales                                                                                                                                                                                                                                             | UI-06, WATCH-06, DISP-01/02        | Core + SDL + physical                               |
| T-46    | Full 64-codepoint/256-byte names including accents/combining characters, pixel-fit ellipsis, stable badge and columns, neutral `Ana / Luis` action labels                                                                                                                                                                                                                                      | UI-07, SYNC-08, I18N-08            | Contract + SDL + font check                         |
| T-47    | Settings > Set history: ordered read-only results, fresh empty uses match.no_history; stale/missing uses only sync.stale and hides rows; updated/changed match, back navigation, HID hidden, no command                                                                                                                                                                                        | UI-07, UI-05, SYNC-08              | SDL + contract                                      |
| T-48    | Catalog exact approved copy, missing-key and placeholder parity, session code title/hints, unavailable feature, startup diagnostic code and settings.percent distinct from battery.percent; no sound                                                                                                                                                                                           | I18N-08, WATCH-01/12               | CI + SDL                                            |
| T-49    | RequestModeChange; uncertain outcome dialog in all locales; Cancel/Back preserves uncertainty and preference; Confirm does not fabricate ACK; old-session fencing failure blocks transition; stale attempt callbacks ignored                                                                                                                                                                   | SYNC-06, WATCH-07, I18N-08         | Core + SDL + React integration                      |
| T-50    | Restore persisted HID/SYNCHRONIZED/AUTOMATIC; v1–v4→v5 atomic migration preserving valid v4 choice, locale/display and bond; missing/invalid/unsupported preference; temporary outage; interrupted/failed/cancelled switch; restart after failed preference save; always disarmed, no replay                                                                                                   | SYNC-06, WATCH-12, SYNC-11         | Core + host persistence + NVS/physical              |
| T-51    | Verified mode switch then settings save failure: full-screen localized title/Retry; repeat failure then successful save; count persistence calls and assert no repeated fencing, pairing, connection setup, verification or scoring; one in-flight write despite repeated taps; stale callback/context invalidation blocks completion; old channel remains fenced and success returns disarmed | SYNC-06, WATCH-12, I18N-08         | Core + SDL + mock settings/transport + NVS/physical |
| T-52    | Automatic startup native/HID/neither, stale handshake, late native arrival, lost GATT with uncertain command, manual override and persistent policy distinct from channel                                                                                                                                                                                                                      | SYNC-11, SYNC-06                   | Core + SDL + G4                                     |
| T-53    | GATT framing min/max payload, full snapshot, malformed/oversize/duplicate/missing/out-of-order fragments, timeout, epoch reset, bounded memory and no partial dispatch                                                                                                                                                                                                                         | SYNC-12                            | C++/TS golden fixtures + native/ESP32 integration   |
| T-54    | Native permission denied/off, scan, bonding/cache, app lifecycle, exclusive route, authenticated capabilities; actual PWA and native prepared cold launch with Wi-Fi/data off                                                                                                                                                                                                                  | REACT-10, SYNC-04/11/12, NFR-06/09 | Native + actual iPad/watch                          |
| T-55    | All three mode choices, effective status, distinct PWA/native instructions, discovery and unavailable states in all three locales; approved layout and error/Retry unchanged                                                                                                                                                                                                                   | SYNC-06/11, I18N-08                | SDL + design review                                 |

### 11.3 Suggested contract fixtures

`contracts/hid-v2-fixtures.json`: four-action cases (including retired U as unmapped) with `action`, `usageId`, `domCode`, `modifiers`, `downReport`, `upReport`. Assert both sides, including unmapped key and negative cases. Fixture does not replace GATT descriptor or simulate iPad. New commands require version change and coordinated deployment; never reuse existing codes for a different meaning. Run same fixtures under every locale; no new wire field for locale. Conditional `sync-v3.schema.json` and fixtures cover commands, full snapshot, COMMAND_STATUS, STATUS_REQUEST, ACK/NACK, malformed inputs, revision and scope, and stale/reconnect policy; share hash/version with React. Test both successful and rejected history mutations, including persisted state.

## 12. CI/CD and engineering deliverables

```mermaid
flowchart LR
    PR[Pull request] --> L[Lint / format / type checks]
    PR --> H[Host build + CTest]
    PR --> F[Firmware build esp32s3]
    PR --> W[React checks in existing repo]
    PR --> I[Catalog / font / layout checks]
    L --> G[Quality gate]
    H --> G
    F --> G
    W --> G
    I --> G
    G --> R[Release candidate]
    R --> QA[Manual physical testing / evidence]
    QA --> V[Hardware-validated release]
```

React checks run in its existing repo; do not assume automated cross-repo pipeline. Each PR links requirements, tests, contract version and risk. C++ lint (`clang-format`, `clang-tidy` where viable), existing TS lint/tests, hardware-free tests, pinned SDK/container builds and minimal secrets. Cache dependencies keyed by lock/SDK, not branch alone. Experimental emulator is not merge gate. Publish artifacts with commit/version, checksums, flash instructions and nonsecret effective sdkconfig. Manual hardware release gate until dedicated runner exists. OTA, signing and automatic rollback require later ADR.

Localization gate runs deterministic generator in check mode; fail duplicate, missing, empty or unexpected keys, invalid UTF-8, placeholder mismatch, missing glyphs, stale generated files or untranslated critical screens. Review generated font size and actual target partition budget. Save simulator screenshots per locale/state as QA evidence; require review of readability (visual approval is distinct from automated size checks). Never claim physical validation based on screenshots.

## 13. Preferred synchronized MVP — conditional decision and protocol

### 13.1 Approved Bluetooth-only transport topology

| Distribution      | Watch role                         | iPad role                                      | Capabilities                                                         |
| ----------------- | ---------------------------------- | ---------------------------------------------- | -------------------------------------------------------------------- |
| React PWA         | BLE HID peripheral (HOGP keyboard) | OS HID host; foreground keyboard adapter       | Four A/Q/B/W commands; no reverse score channel                      |
| React + Capacitor | BLE peripheral, custom GATT server | Native central via CoreBluetooth plugin/bridge | Full logical v3 protocol including snapshot, status and confirmation |

Same firmware and shared application/controller/UI; same React engine and guarded mutation use cases. Wi-Fi/SoftAP/WebSocket/cloud relay are out of MVP and not fallback candidates. Both paths operate without Wi-Fi/data or external infrastructure once match is prepared offline. Safari does not need Web Bluetooth. The native app uses Capacitor runtime detection and selects its GATT adapter; PWA selects keyboard adapter. Do not mount both scoring input adapters in the native app. Keep platform-specific code outside scoring engine.

**GATT service contract (proposed, freeze at G0):** allocate stable custom 128-bit UUIDs in a versioned registry (not HID service UUIDs). `DeviceInfo` read: protocol versions, frame limits, firmware and supported modes (no match data); `WatchMessages` indicate or notify: watch HELLO, COMMAND, STATUS_REQUEST, SNAPSHOT_REQUEST, liveness; `AppMessages` write with response: app HELLO/handshake, snapshots, ACK/NACK, COMMAND_STATUS, liveness; `SessionControl` write/read/indicate for bounded authentication/session lifecycle. Choose notification/indication mode based on measured throughput and flow control. Subscription or successful ATT write/indication is link delivery only, not business ACK. Use authenticated encrypted link with application session proof, explicit pairing window and one controller/host; verify actual pairing security and MITM resistance at G0. Do not treat a short code alone as sufficient authentication; rate-limit, expire and avoid logging credentials. Gate match data and commands on authenticated session, compatible required capabilities and explicit React opt-in. Handle permission denied/off, subscription removal, service cache and rediscovery, background/foreground transitions and invalidated app context. On disconnect disarm, invalidate live snapshot and reconcile pending outcome before new scoring.

**Framing (reference design, freeze before implementation):** retain UTF-8 JSON logical v3, add independent BLE framing version 1. Each fragment has 12-byte binary header: version u8, flags u8 (reserved zero), messageId u32 LE, chunkIndex u16 LE, chunkCount u16 LE, totalBytes u16 LE; payload length is characteristic value length minus header. Limit logical payload to 8192 bytes initially, negotiated usable ATT operation size minus header (use actual platform write/notification limits; support baseline 20-byte value), bounded chunk count ≤1024, one in-flight message per direction, no interleaving within a message. Validate exact count/index/length, total bounds and UTF-8 only after reassembly; identical duplicate fragment ignored, conflicting duplicate/missing/out-of-order fragment rejected or explicitly recovered, partial frame never updates state. Bounded timeout proposed 5 s adjusted by G0 measurements; clear buffers on session/epoch change; monotonic message IDs within connection, no reuse while active. Serialize writes and apply bounded backpressure; on failure discard incomplete frame and recover snapshot/status without blindly resending COMMAND. Validate entire logical schema and scope before dispatch. GATT application ACK/NACK remains separate from transport acknowledgement. Measure memory/latency under minimum and negotiated payload sizes, including 64-code-point names and max supported history. If size/throughput fails, optimize encoding only by explicit ADR and interoperable fixtures; never silently truncate history. Logical v3 schema compatibility must be explicit, not inferred from framing version.

**Native integration:** use `Capacitor.isNativePlatform()` and `getPlatform() === 'ios'` at composition root; install compatible BLE plugin or native bridge, configure Bluetooth usage description and permissions, implement scan/filter by service UUID, select device, connect, discover services, subscribe, write, disconnect, handle lifecycle. Pin dependency, Xcode/iPadOS deployment requirements and signing/distribution at G0. App store or development provisioning is deployment, not match-time dependency. Shared remote-command-handler and score projection; separate HID and GATT adapters and test mocks. No web scoring engine rewrite.

### 13.2 Logical protocol (JSON v3 over BLE framing v1)

This revision supersedes synchronized v2, not the HID v2 mapping. Proposed logical contract is mandatory in semantics for a synchronized MVP, with GATT encoding/framing/authentication parameters frozen at G0 after inspecting actual React. Both endpoints negotiate/require logical v3 and BLE framing v1; no silent v2 downgrade or partial score UI. The native BLE bridge transports authenticated messages; iPad/existing scoring authority projects state. Formalize `contracts/sync-v3.schema.json` and golden fixtures in WP-01/WP-13. Examples below are synthetic IDs/data and do not imply deployed code.

Every application message contains `v:3`, `type`, `sessionId`, `matchId` (nullable only for explicitly no active match/session-level messages); bind controller identity to authenticated session, and include `controllerId` on HELLO/COMMAND/STATUS_REQUEST. Command responses correlate `commandId` and scope. IDs are bounded opaque strings; revisions are non-negative safe integers (≤ JavaScript MAX_SAFE_INTEGER). Use one immutable snapshot per authoritative revision; revision increments on any change to projection including names, rules, eligibility and history, not on heartbeat or progress-only status. Do not mix authority and transport status. Unknown protocol version blocks arming.

```json
{ "v": 3, "type": "HELLO", "controllerId": "watch-01", "sessionId": "s-01", "matchId": "m-01" }
```

Native app responds with a versioned HELLO carrying runtime and capability advertisement; matchId may be null before selection. This is a proposed additive logical-v3 handshake extension, required by v1.7 GATT peers; no implicit compatibility with earlier WS implementations. Session identity/proof is established through SessionControl; HELLO alone does not authenticate.

```json
{
  "v": 3,
  "type": "HELLO",
  "controllerId": "watch-01",
  "sessionId": "s-01",
  "matchId": null,
  "client": { "platform": "IPADOS", "runtime": "CAPACITOR", "appVersion": "1.0.0" },
  "capabilities": [
    "SCORE_SYNC",
    "TEAM_NAMES",
    "SET_HISTORY",
    "COMMAND_ACK",
    "COMMAND_CONFIRMATION"
  ],
  "framingVersion": 1
}
```

Required capabilities must all be validated for synchronized mode; malformed, unsupported or unauthenticated HELLO never arms. The watch advertises its own supported capabilities/version in DeviceInfo and HELLO. Freeze schema and handshake ordering with session authentication at G0.

```json
{
  "v": 3,
  "type": "COMMAND",
  "sessionId": "s-01",
  "controllerId": "watch-01",
  "matchId": "m-01",
  "commandId": "c-010",
  "expectedRevision": 17,
  "action": "ADD_POINT_A"
}
```

Complete example matching the supplied prototype (set 2, A has won set 1, 3–2 games, 15–30 points; null names render localized Pareja A/B in Spanish). Set 1 result is illustrative, not visible in the prototype. For actual names, the authority sends e.g. `{"slot":"A","name":"Ana / Luis"}` instead of null:

```json
{
  "v": 3,
  "type": "SNAPSHOT",
  "sessionId": "s-01",
  "matchId": "m-01",
  "revision": 18,
  "status": "ACTIVE",
  "currentSetNumber": 2,
  "teams": [
    { "slot": "A", "name": null },
    { "slot": "B", "name": null }
  ],
  "score": { "points": ["15", "30"], "games": [3, 2], "sets": [1, 0] },
  "scoring": { "situation": "REGULAR", "advantageTeam": null, "tieBreakType": null },
  "setHistory": [
    { "setNumber": 1, "kind": "STANDARD", "games": [6, 4], "tieBreakPoints": null, "winner": "A" }
  ],
  "allowedActions": ["ADD_POINT_A", "REMOVE_POINT_A", "ADD_POINT_B", "REMOVE_POINT_B"]
}
```

| Field                   | Type / invariant                                                                                                                                                                                                                                                                      | Presentation                                                                                                   |
| ----------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------- |
| `status`                | `ACTIVE`, `FINISHED`, `NO_ACTIVE_MATCH`; no active match has null matchId, currentSetNumber, score and scoring; empty history/actions; teams may be null                                                                                                                              | No invented score; finished may allow correction only via allowedActions                                       |
| `currentSetNumber`      | 1-based authoritative current set; last played set when finished; null with no match                                                                                                                                                                                                  | SET 2 etc.; never derive from sets won                                                                         |
| `teams`                 | Exactly two entries in A/B order for active/finished; `slot` A/B; `name` required nullable UTF-8 string                                                                                                                                                                               | Stable badge + one-line ellipsized name or local fallback; never use names as IDs                              |
| `score.points`          | A/B tuple of canonical tokens `0`, `15`, `30`, `40`, `AD` for ordinary situations; digit strings for tie-break                                                                                                                                                                        | Render AD as locale token; all values from authority; no watch arithmetic                                      |
| `score.games`           | A/B tuple of nonnegative integer current/last displayed games (authority defines finalized-display values)                                                                                                                                                                            | Games column                                                                                                   |
| `score.sets`            | A/B tuple of nonnegative sets won                                                                                                                                                                                                                                                     | Sets column                                                                                                    |
| `scoring.situation`     | `REGULAR`, `DEUCE`, `ADVANTAGE`, `GOLDEN_POINT`, `TIE_BREAK`                                                                                                                                                                                                                          | Localized tag; current situation, not inferred from score; GOLDEN_POINT only when rule is active at this point |
| `scoring.advantageTeam` | A/B only for ADVANTAGE, null otherwise                                                                                                                                                                                                                                                | Indicate authoritative team with advantage                                                                     |
| `scoring.tieBreakType`  | `SET` or `MATCH` only for TIE_BREAK; null otherwise                                                                                                                                                                                                                                   | Localized tie-break / super tie-break tag                                                                      |
| `setHistory`            | Ordered completed-set summaries, each `setNumber`, `kind` (`STANDARD` or `MATCH_TIE_BREAK`), `games` A/B or null for match tie-break, `tieBreakPoints` A/B or null, `winner` A/B. Match tie-break requires tieBreakPoints; no fabricated games. No current unfinished set in history. | Secondary read-only history or compact reviewed summary; full replacement after correction                     |
| `allowedActions`        | Unique subset of four stable action IDs                                                                                                                                                                                                                                               | Only authority determines eligibility; busy/disarmed/wake guards further restrict locally                      |

All score arrays fixed in A/B order. `teams.name` may be null when absent; trim empty names to null at authority. Keep A/B badges visible; sanitize control characters, UTF-8 validate, render single-line pixel-fit ellipsis at a safe grapheme boundary without mutating the snapshot; use local A/B fallback when glyphs unavailable (see §10.5). Do not transmit HTML or prelocalized messages. Proposed bounds to validate at G0: 64 Unicode code points/256 bytes per name, 16 completed sets (must cover all supported existing match formats; raise bound if needed rather than silently truncate history), 8 KiB frame, safe integer counts, bounded parser depth. Reject oversize/invalid frames without partial UI update, disarm and resync if needed. No raw point history transmitted; history is authoritative display projection. Never infer rule tags by inspecting 40–40. ADVANTAGE requires matching `AD` token for advantage team; set/match tie-break points numeric; schema and authority projection tests enforce consistency, not a second scoring engine. For FINISHED, render final summary and suppress live scoring tag when appropriate; authoritative score/history still present. `NO_ACTIVE_MATCH` is explicitly non-score state; old match session is invalidated and no commands allowed.

Example non-terminal response for a correction requiring an iPad dialog (separate command):

```json
{
  "v": 3,
  "type": "COMMAND_STATUS",
  "sessionId": "s-01",
  "matchId": "m-01",
  "commandId": "c-011",
  "status": "AWAITING_CONFIRMATION",
  "revision": 18,
  "confirmationReason": "CROSS_BOUNDARY_CORRECTION",
  "confirmationExpiresInMs": 120000
}
```

```json
{
  "v": 3,
  "type": "STATUS_REQUEST",
  "sessionId": "s-01",
  "controllerId": "watch-01",
  "matchId": "m-01",
  "commandId": "c-011"
}
```

```json
{
  "v": 3,
  "type": "ACK",
  "sessionId": "s-01",
  "matchId": "m-01",
  "commandId": "c-011",
  "revision": 19,
  "status": "APPLIED"
}
```

```json
{
  "v": 3,
  "type": "NACK",
  "sessionId": "s-01",
  "matchId": "m-01",
  "commandId": "c-011",
  "revision": 18,
  "status": "REJECTED",
  "reason": "CONFIRMATION_DECLINED"
}
```

ACK and NACK examples are alternative outcomes, not both valid for the same command. ACK after commit accompanies full authoritative snapshot at committed revision (or newer fresh snapshot if subsequent legitimate update); watch shows confirmation only when correlated terminal ACK is known and snapshot reconciled. NACK means definitively no mutation for that command, never transport uncertainty. Include current authoritative revision; send fresh snapshot on stale/invalid context where authorized. Command status `PROCESSING` or `AWAITING_CONFIRMATION` has no terminal effect. `STATUS_REQUEST` returns recorded current status or immutable terminal response; if authority cannot establish outcome, respond `COMMAND_STATUS` with `status: UNKNOWN_OUTCOME` (not NACK), trigger disarm/reconciliation. `confirmationReason` required for awaiting confirmation: `CROSS_BOUNDARY_CORRECTION`, `COMPLETED_MATCH_CORRECTION`, `OTHER`; map to `confirm.cross_boundary`, `confirm.completed_match`, `confirm.other`. `confirmationExpiresInMs` nullable if policy has no deadline; nonnegative remaining duration from authority, not a client failure timeout. The watch does not send an approve command.

Session authentication, bounded message validation, one active controller, command deduplication and revision guards remain mandatory. No same command ID with a different payload; repeated identical ID retrieves existing progress/outcome, never reruns scoring. No automatic retransmission by watch. Use heartbeat PING/PONG or equivalent authenticated application liveness frames and full snapshot request (`SNAPSHOT_REQUEST`, session/match scoped); authoritative PONG carries current match/session and revision so an unchanged snapshot remains fresh when the authority confirms the same revision. BLE link-only liveness is insufficient. A newer revision triggers full snapshot retrieval if the push was missed; suspend score controls until reconciled. A heartbeat never resolves a command by itself; finalize schema, authentication and transport limits in G0. User-facing protocol codes are never raw labels.

### 13.3 Feasibility gate and transport decision

WP-11 runs in E0. Validate conventional HID keyboard in Safari and installed PWA; native Capacitor CoreBluetooth central against ESP32-S3 custom peripheral; actual hardware may block final evidence until G4. Prove device discovery, permissions, service UUID discovery, encrypted pairing/bonds, app authentication and handshake, subscription/writes, MTU/framing with full snapshots, manual changes, confirmation, reconnect and deduplication. Test HID/GATT coexistence on one BLE stack including iPadOS service caching, HID bond and GATT session to the same host, repeated mode switches, and disabled old input route. If simultaneous service exposure fails, use mode-specific service/advertising configuration with safe disconnect/reconnect and explicit discovery; do not claim zero-touch automatic discovery until proven. Automatic may offer explicit native discovery then HID setup on a disarmed startup; inability to support that policy requires documented product review. Verify both distributions with Wi-Fi/data disabled, including prepared cold launch and match persistence. Test battery, range, throughput and latency on representative device; report PASS/FAIL/BLOCKED/NOT RUN. No external router, SoftAP or WS fallback. If G0/G4 fails, explicitly approve interim HID-only release with synchronization blocked, not partially implemented. Simulator cannot establish RF, iPadOS or battery proof.

**Automatic policy:** persist `ModePreference` independently of effective `TransportMode` (None/Hid/Synchronized). At disarmed cold boot or explicit idle setup, if no uncertain command remains, offer bounded native discovery (proposed 10 s). Prefer authenticated, version-compatible native session with required capabilities; require fresh authoritative snapshot and remote opt-in for scoring. If no eligible native session, offer bonded/usable HID with manual foreground/match verification and explicit acceptance, or explicit HID pairing when no bond exists; no active route until verified. Auth/version failure is visible; do not silently switch from a failed or uncertain active native session. After selection latch the effective channel until explicit safe switch, even if a native app arrives later. Reconnect same channel; no fallback or replay. Manual preferences restrict available routes. Automatic preference remains AUTOMATIC irrespective of effective channel; no save needed for automatic boot resolution. Explicit preference changes follow §13.4, fence old route, verify target, persist preference (not effective channel), preserve save-only retry and 900 ms rearm. If no verified target, no successful selection commit. A stale handshake/callback from another discovery epoch cannot change route. HID-only build disables Automatic and Synchronized.

**Fencing:** disable old watch send route and drain/neutralize HID report; native app disables HID keyboard scoring and revokes old GATT session/confirmation at authority before new route is enabled. PWA cannot acknowledge HID channel shutdown; require operator to disable remote opt-in/leave old scoring screen, verify foreground target and actual scoreboard, and ensure watch no longer emits HID before GATT authorization. Never interpret OS keyboard connection as PWA identity. If old GATT authority cannot guarantee outstanding confirmation cannot commit later, block transition even after operator verification. No automatic migration between PWA/native match stores; discover existing shared/offline persistence and require operator to select/verify same intended match. Do not infer identity from team names or stale cache.

### 13.4 Session, protocol and concurrency requirements

- One authenticated controller per active match for MVP; explicit authorization (e.g. short-lived one-time code with rate limiting and trusted encrypted channel, selected during G0). Origin checking alone is not authentication. Credentials never logged. Reject unknown versions, unauthenticated messages, wrong scope, malformed or oversize values; never reveal unrelated match data. Validate expectedRevision before proposing and again before committing after confirmation.
- Authority serializes manual and remote mutations. Every applied mutation and display projection update increments revision. Deduplication/outcome ledger and mutation atomic/durable within supported scope; otherwise invalidate session across restart and never blindly resend. One unresolved command per watch. Keep bounded outcomes for active session and recovery horizon (proposed minimum 10 minutes after terminal result, subject to resource/discovery gate); if outcome expired, return UNKNOWN_OUTCOME, not fabricated rejection. Reject same ID with different payload. ACK only after commit; repeated status requests return recorded result. Preserve terminal idempotency even if pending status arrives later. Snapshot without correlated ACK is not proof of application.
- Ignore lower revision or wrong-scope snapshot. Same revision accepted only as identical refresh; conflicting data is protocol error. Revision resets only after authenticated new session/full snapshot. Validate full snapshot before updating visible score; do not merge partial fields. Keep history and scoring situation consistent with correction replay. Distinguish user-defined names from localized copy.
- Mode switch originates from Settings > Control mode, after explicit confirmation of a different available option. Disarm; settle pending operation or mark uncertainty and require operator verification before proceeding, stop old channel, invalidate epoch/snapshot, establish and verify match/new channel and required React opt-in, then return disarmed for explicit 900 ms hold. Cancel/same choice makes no channel change. A pre-save transport/verification failure remains safely disarmed with localized failure and explicit recovery/selection, never automatic rollback or HID fallback. A post-verification persistence failure uses the dedicated save-only retry state below. No new command while switching. See §10.5. Old pending confirmation must be cancelled by authority when old session is invalidated if not committed; already committed result remains recorded. Never authorize HID and GATT scoring simultaneously, never replay after switch. HID-only build omits all score and score-derived metadata. No production point history stored on watch; no command queue surviving reboot.
- Core mode-switch lifecycle (local events, not wire messages): `RequestModeChange(targetPreference)` → reconcile old command → `AwaitingOperatorVerification` if outcome unknown → `ModeSwitchVerificationConfirmed` or `ModeSwitchVerificationCancelled` → fence old channel → connect/verify new context → `SavingPreference` (atomically save preferredMode) → `ModeSwitchCompleted`; pre-save failures enter `ModeSwitchFailed`, persistence failures enter `SaveFailed` via `ModeSwitchSaveFailed`. Use per-attempt ID, epoch, target and context guards; stale callbacks cannot advance a new attempt. Verification dialog uses `settings.mode_switch_uncertain`, `common.cancel`, `common.confirm` as in §10.5. Cancel keeps old durable selection and unresolved uncertainty, never rearms. Confirmation means the operator inspected/corrected the actual iPad scoreboard; do not fabricate terminal command status. Before enabling new scoring, ensure the old authority cannot later commit a pending command (cancel pending confirmation or invalidate/fence the old session at the authority; for HID finish/neutralize transmission and disable its input route). If that cannot be established, fail safely and require explicit retry; human verification is not fencing. Persist the target only after fencing and verification; no preference change on failed/cancelled attempt before a successful durable commit. A failed save keeps controls disarmed and no new scoring authorization. Boot always revalidates the selected channel/context and does not restore an armed state.
- **Persistence-only retry:** `SavingPreference` → `SaveFailed` → `ModeSwitchSaveRetryRequested` → `SavingPreference` → `ModeSwitchCompleted` (or `SaveFailed` again). At failure, old transport is already fenced and target connection/context verified. Retain attempt ID, target, validated context/epoch and pending settings value in RAM. Keep the prior durable preference unchanged; no command route is authorized while saving or failed. `Retry` invokes only `ISettingsStore` atomic save for that target, with no new `RequestModeChange`, no old-channel fencing call, no pair/connect, operator verification or command retransmission. Serialize writes, disable Retry during a write, correlate callbacks to attempt/target/context and ignore stale or duplicate completions. A successful durable commit completes once; return disarmed, require normal rearm. If context becomes invalid, keep scoring disabled and block completion; recover/revalidate separately before enabling save-only Retry or explicitly abandon the attempt and safely fence the target before a new selection. If context invalidates during a successful commit, the committed preference is durable but readiness/arming remain blocked until fresh verification; never claim an active verified switch on stale context. No automatic rollback or implicit old-channel activation. Reboot discards the RAM attempt and loads the last actually committed supported preference. The full-screen UI contract is §10.5; settings schema remains v5.

### 13.5 Confirmation lifecycle, timers and rejection vocabulary

The ordinary response deadline is for obtaining initial progress or terminal response, **not** for waiting for a human. Proposed starting values (G0 measurement and product review): heartbeat 2 s; liveness stale after 6 s; initial command response 2 s; query pending status every 2 s or equivalent push with correlated refresh; authority modal expiry 120 s (configurable policy, not a watch failure timer). A pending confirmation can outlast initial response deadline. If initial response is lost, query status before classifying uncertainty; if a valid awaiting-confirmation status arrives, continue tracking rather than treating it as terminal. Authority may report no expiry explicitly. On healthy heartbeats but missing correlated status, query outcome; use a separate bounded status-response deadline (proposed 6 s) before uncertainty. Do not clear pending on heartbeat alone. Display expiry countdown only if design chooses and authority provides remaining duration; reaching zero requests outcome, never synthesizes NACK. If modal expiry occurs, authority closes it and records definitive `CONFIRMATION_EXPIRED` only if no commit. Human waiting time excluded from ordinary latency KPI; measure initial waiting-status and approval-to-commit separately.

```mermaid
sequenceDiagram
    participant W as Watch
    participant R as React / scoring authority
    participant U as iPad user
    W->>R: COMMAND(id, revision, action)
    R-->>W: COMMAND_STATUS(AWAITING_CONFIRMATION, id, reason)
    R->>U: Show confirmation dialog
    loop Until user decision / expiry
        W->>R: STATUS_REQUEST(id)
        R-->>W: Current correlated status
    end
    alt Approved and still valid
        U->>R: Approve
        R->>R: Revalidate and commit once
        R-->>W: ACK(id, revision) + full SNAPSHOT
    else Declined, cancelled, expired or stale
        R-->>W: NACK(id, reason, revision) + fresh state if authorized
    else Link lost / result unknown
        W->>W: Disarm, mark uncertain, no retry
        W->>R: On recovery query outcome and snapshot
    end
```

| State                 | Watch behavior                                                                                                     | Authority behavior                                                                            |
| --------------------- | ------------------------------------------------------------------------------------------------------------------ | --------------------------------------------------------------------------------------------- |
| Processing            | Press feedback; all four buttons temporarily unavailable; no optimistic score                                      | Validate scope/eligibility; report progress if needed                                         |
| Awaiting confirmation | Localized “Confirm on the iPad”; old score remains authoritative if fresh; busy; no normal timeout, no new command | Stage proposal without commit, release mutation lock, modal remains correlated; report status |
| Applied               | Confirm only when ACK and reconciled snapshot known                                                                | Revalidate on approval, atomic commit/revision/ledger, emit ACK and snapshot                  |
| Rejected              | Show localized reason; do not change score locally; use fresh snapshot                                             | Record NACK only if no mutation; close associated dialog                                      |
| Resolving / uncertain | Status query, fresh snapshot; disarm if outcome cannot be established; instruct check iPad; no retry               | Return existing progress or terminal ledger; if unknown, report UNKNOWN_OUTCOME               |

If a manual mutation occurs while dialog is open, invalidate original proposal and return `STALE_REVISION` without committing it; never apply to changed match. Match change, explicit remote disable or invalidated session cancels staged proposal (if not committed) and yields scoped reason when deliverable. Existing modal guard still blocks unrelated HID input; modal opened by the command is not itself a reason to terminate a valid sync session. True app blur/navigation/security invalidation still disarms and cancels uncommitted proposal under existing policy. A lost ACK/connection while waiting does not imply cancellation: old command may have committed; query after recovery if authorization/scope permits, otherwise instruct operator to verify iPad. No local cancellation on dim/wake or power timeout. Out-of-order progress after terminal is ignored. Do not hold React mutation mutex for human decision; use revision-bound staged candidate and idempotent terminal ledger. Cancel/expire races with approval must resolve atomically to one terminal outcome.

NACK reason mapping is exhaustive for the v3 baseline (PRD §5.6 and §18.3). Codes are stable, not localized on the wire. If new engine reasons appear, map to these or explicitly extend the versioned contract and all three catalogs. Unknown future reason maps to `error.generic` with diagnostics; distinguish unknown _reason_ in a definitive NACK from `UNKNOWN_OUTCOME`, which is not a rejection. Wrong session/auth errors can be exposed only to authorized requester without private match data.

| Reason code              | Localization key               |
| ------------------------ | ------------------------------ |
| `NO_ELIGIBLE_POINT`      | `error.no_eligible_point`      |
| `NOT_ALLOWED`            | `error.not_allowed`            |
| `STALE_REVISION`         | `error.stale_revision`         |
| `INVALID_HISTORY`        | `error.invalid_history`        |
| `PERSISTENCE_FAILED`     | `error.persistence_failed`     |
| `WRONG_SESSION`          | `error.wrong_session`          |
| `WRONG_MATCH`            | `error.wrong_match`            |
| `BUSY`                   | `error.busy`                   |
| `NO_ACTIVE_MATCH`        | `error.no_active_match`        |
| `REMOTE_DISABLED`        | `error.remote_disabled`        |
| `INELIGIBLE_CONTEXT`     | `error.ineligible_context`     |
| `MATCH_FINISHED`         | `error.match_finished`         |
| `MATCH_FINALIZED`        | `error.match_finalized`        |
| `CONFIRMATION_DECLINED`  | `error.confirmation_declined`  |
| `CONFIRMATION_CANCELLED` | `error.confirmation_cancelled` |
| `CONFIRMATION_EXPIRED`   | `error.confirmation_expired`   |
| `INVALID_ACTION`         | `error.invalid_action`         |
| `PROTOCOL_MISMATCH`      | `error.protocol_mismatch`      |
| `UNKNOWN`                | `error.generic`                |

For `CONFIRMATION_CANCELLED` use explicit modal dismissal/context cancellation where no more specific reason applies. `MATCH_FINISHED` is disallowed ordinary increment; `MATCH_FINALIZED` means correction blocked by finalization policy. `NOT_ALLOWED` generic domain guard; `INVALID_HISTORY` unsafe replay; `PERSISTENCE_FAILED` only if rollback/no mutation guaranteed (otherwise UNKNOWN_OUTCOME). `BUSY` for a distinct command rejected because one is pending, never for a status request about the original pending command. Unknown outcome is shown using `feedback.uncertain`, not `error.generic`. HID cannot receive these codes; iPad displays them using its own locale. CI asserts every defined code and confirmation reason has a valid mapping in every locale.

## 14. Architecture Decision Records (baseline)

| ADR     | Status                                                         | Decision and rationale                                                                                              | Consequence / reconsider if                                                                                                                                             |
| ------- | -------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| ADR-001 | Revised v1.2                                                   | BLE HID v2 is mandatory fallback; four keyboard actions                                                             | No ACK or source identity; no score in HID; real keyboard gate                                                                                                          |
| ADR-002 | Proposed                                                       | Existing engine remains authority                                                                                   | Watch only renders canonical snapshot in sync; no duplicate rules                                                                                                       |
| ADR-003 | Proposed                                                       | Shared LVGL 9 host and firmware                                                                                     | Pin versions; incompatible BSP requires review                                                                                                                          |
| ADR-004 | Proposed                                                       | Ports/adapters, portable C++ core                                                                                   | Small abstractions; do not abstract all ESP-IDF                                                                                                                         |
| ADR-005 | Proposed                                                       | ESP-IDF, official BSP/HID example                                                                                   | Build gate; BLE stack depends on proven compatibility                                                                                                                   |
| ADR-006 | Proposed                                                       | Safe disarm, no replay/persistent command queue                                                                     | Manual correction for uncertain send; score integrity first                                                                                                             |
| ADR-007 | Proposed                                                       | Mandatory desktop simulator, optional esp-emu                                                                       | Cannot replace physical tests                                                                                                                                           |
| ADR-008 | Revised (PBW-117)                                              | PWA reuses the existing Remote Controller path and configuration; no per-match opt-in                               | Global HID risk remains; mitigated by guards and watch arm                                                                                                              |
| ADR-009 | Superseded by ADR-019 (v1.7)                                   | Previous local WebSocket candidate withdrawn; retain early G0 gate for dual BLE                                     | No Wi-Fi/cloud fallback; physical offline evidence required                                                                                                             |
| ADR-010 | Proposed                                                       | Offline compiled UTF-8 catalogs, runtime language choice, Spanish default/fallback                                  | Shared font and locale tests mandatory; no runtime network dependency; Spanish-only exception needs approval                                                            |
| ADR-011 | Proposed v1.2                                                  | Team-specific removal via transactional existing-domain history correction                                          | Preserve other events; reject invalid replay; discover actual engine/history first                                                                                      |
| ADR-012 | Product-owner layout approved v1.4; transport design proposed  | Shared LVGL design with score-aware and score-free variants, explicit exclusive mode switch                         | No speculative score or automatic fallback/replay; design review before production UI                                                                                   |
| ADR-013 | Proposed v1.3                                                  | Sync v3 full projection and explicit non-terminal confirmation with correlated outcome ledger                       | Complete authoritative display; no human-wait false timeout; topology/engine feasibility gated                                                                          |
| ADR-014 | Product decision v1.3; defaults proposed                       | Orthogonal display and arm state; dim keeps arm, full wake touch consumed, asleep disarms                           | Fewer unlocks during play; validate longer sleep threshold, power and wake behavior                                                                                     |
| ADR-015 | Proposed v1.3                                                  | Stable reason codes and complete shared wording inventory; local translation, not wire prose                        | All locales/unknown reason tests mandatory; HID unchanged                                                                                                               |
| ADR-016 | Product decision v1.4                                          | Approve stacked cards, waive alternatives; Settings hosts mode selection and set history; locked-footer 900 ms hold | Explicit mode safety, width-bounded name display; v1.5 supersedes runtime-only mode policy; secondary screens still require review                                      |
| ADR-017 | Review resolution v1.5; engineering decision                   | Persist last successfully selected supported mode; use explicit uncertainty dialog and canonical stale-history copy | Settings schema v4 at v1.5, superseded by v5 in ADR-020; mode preference never restores scoring authorization; verify old-channel fencing before switching              |
| ADR-018 | Product-approved v1.6                                          | Full-screen mode preference save failure; Retry performs only the failed save after verified transport transition   | Preserve durable preference until commit, retain target in RAM, keep old channel fenced and scoring disarmed; separate context recovery; no schema or wire change; T-51 |
| ADR-019 | Product-approved v1.7; hardware gate pending                   | PWA HOGP + Capacitor native GATT in one firmware; transport-independent v3, framing v1                              | No Wi-Fi/data/router during prepared matches; exclusive routing, real G0/G4 proof                                                                                       |
| ADR-020 | Product-approved direction v1.7; engineering defaults proposed | Persist Automatic/manual policy separately from effective transport; disarmed setup only                            | Settings v5, preserve v4 choice, no automatic mid-match failover; explicit verification/rearm; T-52–55                                                                  |

Detailed ADRs in `docs/adr/` include context, rejected options, decision, trade-offs, evidence, status and review link. Do not mark proposals accepted without associated gate/evidence.

## 15. Execution plan for specialized agents

### 15.1 Work packages and dependencies

| ID    | Deliverable / suggested agent                                                                                                                                | Depends on                                                   | Evidence / requirements                                                                          |
| ----- | ------------------------------------------------------------------------------------------------------------------------------------------------------------ | ------------------------------------------------------------ | ------------------------------------------------------------------------------------------------ |
| WP-00 | React history/engine, keyboard and toolchain discovery; architect/planner                                                                                    | —                                                            | REACT-01, CORR-01, SIM-01; report and ADRs                                                       |
| WP-01 | Four-action HID v2 and semantic contract/fixtures; architect + firmware/frontend                                                                             | WP-00 interfaces                                             | T-16/29/36–38, frozen HID and sync-v3 contracts; preserve A/B, retire U                          |
| WP-02 | React remote mode, mapper, guards, localized new UI and correction integration; frontend                                                                     | WP-01, WP-14 domain contract                                 | REACT-02–09, I18N-06; T-02–06/25/27                                                              |
| WP-03 | C++ core ports/reducer, unit tests; firmware/domain                                                                                                          | WP-01                                                        | WATCH-04–08, SIM-03, DISP-01–03; T-40/41                                                         |
| WP-04 | LVGL UI + host composition/mock both modes; UI/simulator                                                                                                     | WP-03, WP-12 interfaces, WP-15 design review                 | WATCH-10/12, SIM-01/02/04, I18N-01/02/04/05/07, UI-01–05, DISP-01–03                             |
| WP-05 | ESP-IDF bootstrap, BSP, target build; embedded                                                                                                               | WP-00, WP-01                                                 | SIM-05, WATCH-01/11, DISP-02/03                                                                  |
| WP-06 | BLE HID adapter, pairing/bond, neutral/reconnect; embedded                                                                                                   | WP-03, WP-05                                                 | WATCH-02–09; mock/compile evidence                                                               |
| WP-07 | Integrate UI/core/firmware, settings/power/locale NVS; embedded/UI                                                                                           | WP-04, WP-06, WP-12                                          | WATCH-01–12, I18N-03, DISP-01–03; schema v5 migration and preferred-mode persistence, build/logs |
| WP-08 | CI/artifacts/README/recovery and catalog checks; DevOps                                                                                                      | WP-03/04/05/12 incrementally                                 | SIM-03/05, NFR-07/12                                                                             |
| WP-09 | Integrated QA, iPad/hardware/measurements/locales, both variants if sync selected                                                                            | WP-02/07/08/14 + board; WP-13 if selected                    | G4, NFR-01–12, I18N-01–06; conditional NFR-13/14                                                 |
| WP-10 | Architecture/code review and release; reviewer/orchestrator                                                                                                  | WP-09                                                        | Traceability, bugs, evidence, release                                                            |
| WP-11 | Early dual BLE feasibility: HID PWA, native Capacitor GATT, service coexistence, security, framing and offline proof; architect/frontend/firmware            | E0 in parallel with WP-00; physical hardware as available    | SYNC-04/11/12, ADR-019/020, T-32/52–54                                                           |
| WP-12 | Locale key contract, catalogs, font generator, validation, settings migration; UI/i18n agent                                                                 | WP-00 discovery, WP-03 settings interface (coordinate early) | I18N-01–05/07, ADR-010/015, T-21–24/26/39                                                        |
| WP-13 | Native Capacitor adapter + ESP32 GATT server, framing, authenticated session, automatic policy and mode-switch integration; embedded/frontend                | WP-11 pass, WP-01/02/03/05/14                                | REACT-10, SYNC-01–12, T-30–33/35–38/43/52–55; retain mocks if blocked                            |
| WP-14 | Team-specific correction discovery and implementation in existing engine; frontend/domain                                                                    | WP-00 discovery, WP-01 semantic contract                     | CORR-01–05, ADR-011, T-27/28; atomic replay and regression                                       |
| WP-15 | Approved stacked layout refinement, Automatic/native/PWA connection screens, review, tokens, LVGL mapping, native mockups/fixtures and handoff; design agent | PRD v1.7, prototype and architecture; coordinate WP-00/11/12 | UI-01–07, ADR-012/014/016, T-34/39/42/44–48/55; both variants, three preferences and locales     |

WP-11 and WP-15 start early. WP-01/WP-13 freeze logical v3 schema, BLE framing v1 and reason codes with WP-02/WP-14; WP-12 provides catalogs before UI completion. WP-03 owns display/arm reducer and fake clock, WP-07 owns hardware dim/sleep adapter, settings v5 migration and durable preferredMode, WP-09 validates T-36–55 and power/UX. WP-03 owns save/retry reducer and single-flight guards, WP-04/WP-15 own the full-screen save-failure UI and localized fixtures, WP-07 owns atomic persistence-only retry, and WP-13 ensures the old channel remains fenced and target context recovery is separate; all contribute T-51 evidence. WP-03 owns hold reducer and exclusive mode-switch events/verification, WP-04 owns both footer variants, Settings, uncertainty dialog and history presenter, WP-12 owns revised catalog/font validation, WP-13 integrates native GATT/session-code and Automatic mode flows if selected. WP-07 owns safe hardware diagnostic and capability states. No new work-package IDs needed; scope of existing packages expanded. WP-02, WP-03 and WP-05 can run in parallel after contract, with WP-02 correction integration depending on WP-14. WP-13 is conditional on G0 pass. WP-04 production implementation follows WP-15 review. WP-12 may begin catalog/typography design after discovery; coordinate settings interface with WP-03, then WP-04 consumes generated catalog contract. WP-04 can prototype before core but must preserve interfaces. WP-09 hardware portion blocked until delivery; conventional keyboard spike can run now. If incompatibility discovered, record BLOCKED and evidence-based alternative, never fabricate results.

### 15.2 Spec-Driven Development task template

```markdown
# TASK-ID — title

## Context and requirements

PRD IDs, ADRs, modules, dependencies.

## Observable outcome

Expected behavior and deliverables, not vague goals.

## Scope and non-scope

Allowed files, preserved contracts, prohibited changes.

## Acceptance criteria

Given/When/Then linked to tests and requirements.

## Technical plan

Interfaces, data, risks, edge cases, compatibility.

## Verification

Actually executed commands, results, evidence, outstanding checks.

## Handoff

Changed files, contract version, follow-ups, PASS/FAIL/BLOCKED/NOT RUN.
```

### 15.3 Orchestrator and reviewer rules

- Small testable vertical slices: React A/B/Q/W via keyboard; watch mock A/B/Q/W; physical HID path.
- Never replace scoring engine. Implement synchronized branch only after G0 evidence; do not silently downgrade, add unapproved infrastructure or confuse HID submission with acknowledgement.
- No hardware dependencies in core; no LVGL coupling to BLE.
- Require version-conflict documentation, risks, logs and gate evidence; never approve physical tests using simulator screenshot.
- Record decisions changing requirements, fixtures, interfaces or security; update docs/tests together.
- Review boundaries, connection vs acknowledgement, focus guards, neutral release, no replay, races, persistence, dependencies and compatibility.
- No hardcoded production UI strings outside locale resources; verify catalog/font completeness and unchanged HID semantics. Never treat missing translation as acceptable MVP simply because Spanish fallback exists.
- Intermediate releases: simulator-ready after G2, firmware-build-ready after G3, hardware-validated only G4.

## 16. Validation criteria and open questions

1. Confirm watch SKU/revision, datasheet, battery, pinout, recovery, environmental resistance and side button. Use matching BSP.
2. Confirm React repo/architecture, action origin, offline availability and current localization; source was not supplied.
3. Confirm iPad model, iPadOS, Safari/PWA and keyboard layout; WP-00 before claiming actual compatibility.
4. Pin compatible SDK, BSP, host/target LVGL and font-generation versions; verify build. No firmware compiled for this specification.
5. Validate secure pairing, reconnect and report map with iPad; adjust timing based on evidence; confirm distinct events.
6. Measure runtime, latency, stability and range; PRD targets not manufacturer specifications.
7. Run early bidirectional spike; choose synchronized MVP if feasible, otherwise document blocker and fallback. Never disguise HID limitation. Validate independent correction history and finalization policy.
8. Confirm all three locales fit physical display and actual partition/memory budgets. Review Spanish and Portuguese phrasing with user; if support is infeasible, present evidence and obtain explicit Spanish-only scope decision.

## 17. Technical references

Original references consulted 2026-12-14; LVGL fonts additionally checked for v1.1. Implementation references, not guarantees of arbitrary version compatibility. Pin tags/commits actually used.

- [Waveshare device wiki](https://www.waveshare.com/wiki/ESP32-S3-Touch-AMOLED-2.06) and [official repo, examples, BSP, factory firmware](https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-2.06).
- [ESP-IDF BLE HID device example](https://github.com/espressif/esp-idf/tree/master/examples/bluetooth/esp_hid_device) and [Bluedroid BLE HID example](https://github.com/espressif/esp-idf/tree/master/examples/bluetooth/bluedroid/ble/ble_hid_device_demo).
- [ESP-IDF BLE overview](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/api-guides/ble/overview.html).
- [LVGL PC Simulator](https://github.com/lvgl/lv_port_pc_vscode) and [LVGL on macOS](https://lvgl.io/docs/open/integration/pc/macos).
- [Espressif esp-emu](https://github.com/espressif/esp-emulator) and [ESP-IDF guide](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/api-guides/tools/esp-emu.html).
- [Wokwi ESP32 simulation matrix](https://docs.wokwi.com/guides/esp32).
- [MDN Web Bluetooth](https://developer.mozilla.org/en-US/docs/Web/API/Web_Bluetooth_API) and [browser compatibility](https://caniuse.com/web-bluetooth).
- [LVGL 9 font documentation](https://lvgl.io/docs/open/9.4/details/main-modules/font.html) and [LVGL font converter](https://lvgl.io/tools/fontconverter/).

Architecture decisions, project protocols, defaults, contracts and tests remain project proposals. Vendor references document baseline features; physical watch/iPad validation pending.

## 18. Internationalization architecture (v1.1, extended in v1.2)

### 18.1 Design and boundaries

Use a lightweight, build-time generated string catalog rather than a heavyweight runtime i18n framework or runtime JSON parsing on the watch. LVGL supports UTF-8; actual font glyph coverage is a separate requirement. All three locales share Latin script, so a common font subset can cover their characters. Use one firmware binary and one host UI build. No reliance on network, device locale detection, filesystem language downloads or iPad locale negotiation. All production text, including error states and accessible labels where applicable, resolves from a typed key, not from inline English literals. Internal log IDs and protocol fields are not translated.

```mermaid
flowchart LR
    J[UTF-8 JSON catalogs] --> GEN[Deterministic build-time generator]
    GEN --> CPP[Typed keys + immutable C++ tables]
    GEN --> GLYPH[Required glyph set]
    GLYPH --> F[LVGL font assets]
    CPP --> UI[Shared presenter / LVGL]
    F --> UI
    S[Settings port] --> A[Locale preference / controller]
    A --> UI
    UI --> H[SDL host]
    UI --> E[ESP32-S3 firmware]
```

- `LocaleId` uses stable persisted string values `es-ES`, `en`, `pt-BR`; internal enum may be used, but never persist enum ordinal.
- Catalogs: `src/ui/i18n/catalogs/{es-ES,en,pt-BR}.json`. Spanish is canonical key set and runtime fallback. Stable semantic names such as `connection.disconnected`, not translated text keys. All catalogs have identical keys and valid nonempty values; validate at build time. Reject duplicate keys, including duplicates hidden by ordinary JSON parsing.
- Generate immutable C++ arrays or tables, with `MessageKey` enum and typed lookup. Store static strings with stable lifetime (flash/rodata where toolchain supports); do not allocate dynamic strings for static labels. Generator version and inputs pinned, output deterministic. Generated artifacts checked for drift in CI; decide commit policy in bootstrap.
- `application` owns language preference and emits locale change via same serialized state owner; no LVGL calls from storage callbacks. Presenter resolves message keys on update. Core action IDs, reports, guards, transport, scoring engine and bond remain unchanged.
- Locale selection available in settings while disconnected or locked. Native language labels (Español, English, Português (Brasil)) remain recognizable in all locales. Changing locale disarms; retain link; do not enable score control implicitly. If settings opened while armed, disarm on entry.

### 18.2 Illustrative C++ contract

```cpp
enum class LocaleId { EsES, En, PtBR };
enum class MessageKey {
    TeamA, TeamB, AddPoint, RemovePoint, Pair, Settings, Language,
    Synchronized, StaleScore, Pending, Rejected, MatchFinished,
    Connected, Disconnected, Pairing, Connecting, Locked,
    Enable, Lock, Dim, WakeHint, WaitingConfirmation, CommandSent, NotSent, CheckScore, Wait,
    BatteryUnavailable, StorageError,
    SessionCodeTitle, SessionCodeHint, SessionCodeEnterHint,
    CommonUnavailable, HardwareErrorCode, SettingsPercent,
    Mode, ModeSynchronized, ModeRemoteOnly, ModeHint, ModeSwitchConfirm,
    ModeSwitching, ModeSwitchFailed, ModeSwitchUncertain, ModeUnavailable,
    SetHistory, NoHistory, SetResult, TieBreakResult, Cancel, Confirm,
    ModeAutomatic, ModeAutomaticHint, ModeEffective, ModeSyncHint, ModeHidHint,
    NativeInstructions, DiscoveringNative, NativeNotFound, UseRemoteOnly, VerifyPwa,
    NativeAvailable, BluetoothOff, PermissionDenied, Authenticating, NoWatchFound,
    SelectWatch, SwitchRequired, NoActiveConnection,
    // illustrative enum names; generated from full 149-key catalog
};
constexpr LocaleId kDefaultLocale = LocaleId::EsES;

// Illustrative signatures; generated catalog owns static text storage.
LocaleId parseLocaleOrDefault(std::string_view persistedId);
std::string_view localeStorageId(LocaleId locale);
const char* translate(LocaleId locale, MessageKey key) noexcept;

struct SettingsV5 {
    uint32_t schemaVersion = 5;
    unsigned brightnessPercent = 60;
    unsigned dimBrightnessPercent = 15;
    unsigned dimAfterSec = 60;
    unsigned sleepAfterSec = 300; // 0 = disabled only if supported/approved
    LocaleId locale = kDefaultLocale;
    // Serialize as stable string, not enum ordinal; build default from G0 capability.
    ModePreference preferredMode = defaultSupportedPreference();
};
```

`translate` returns null-terminated UTF-8 text with stable lifetime for static labels. Use LVGL copying label APIs for temporary formatted text; never pass short-lived stack/heap text to static-label APIs. Invalid locale resolves to Spanish; missing translation resolves to Spanish and produces diagnostic in debug (release must fail build validation). Unknown key must not display raw internal identifiers; provide safe localized generic error. Distinguish invalid stored locale (recoverable runtime case) from incomplete source catalog (build failure).

### 18.3 Normative minimum catalog and formatting

The PRD §5.6 and this table share the same keys; production catalog JSONs are generated/validated against this inventory. The ZIP also includes starter JSON catalogs under `i18n-reference/` for the software factory to import (not compiled production assets). The supplied prototype's actual labels include Sincronizado, SET 2, SETS, JUEGOS, Bluetooth, SOLO MANDO · SIN MARCADOR, PAREJA A/B, battery percentage, Ajustes. Replace Bloquear in the primary footer with Atenuar; retain lock/unlock for actual disarm and settings. Add all other required states and reasons below. The v1.4 wording corrections are approved baseline copy; future changes require synchronized updates to both inventories and all catalogs. No Sound row/key in MVP; audio remains FUT.

| Key                                    | es-ES                                              | en                                              | pt-BR                                         |
| -------------------------------------- | -------------------------------------------------- | ----------------------------------------------- | --------------------------------------------- |
| `team.a`                               | Pareja A                                           | Team A                                          | Dupla A                                       |
| `team.b`                               | Pareja B                                           | Team B                                          | Dupla B                                       |
| `action.add_point`                     | Añadir punto                                       | Add point                                       | Adicionar ponto                               |
| `action.remove_point`                  | Quitar punto                                       | Remove point                                    | Remover ponto                                 |
| `action.add_team`                      | Añadir punto: {team}                               | Add point: {team}                               | Adicionar ponto: {team}                       |
| `action.remove_team`                   | Quitar punto: {team}                               | Remove point: {team}                            | Remover ponto: {team}                         |
| `match.set_number`                     | Set {number}                                       | Set {number}                                    | Set {number}                                  |
| `match.sets`                           | Sets                                               | Sets                                            | Sets                                          |
| `match.games`                          | Juegos                                             | Games                                           | Games                                         |
| `match.points`                         | Puntos                                             | Points                                          | Pontos                                        |
| `match.set_history`                    | Historial de sets                                  | Set history                                     | Histórico de sets                             |
| `match.set_result`                     | Set {number}: {a}–{b}                              | Set {number}: {a}–{b}                           | Set {number}: {a}–{b}                         |
| `match.tiebreak_result`                | Tie-break: {a}–{b}                                 | Tie-break: {a}–{b}                              | Tie-break: {a}–{b}                            |
| `match.no_history`                     | Sin sets finalizados                               | No completed sets                               | Nenhum set concluído                          |
| `match.deuce`                          | Iguales                                            | Deuce                                           | Iguais                                        |
| `match.advantage`                      | Ventaja                                            | Advantage                                       | Vantagem                                      |
| `match.advantage_team`                 | Ventaja: {team}                                    | Advantage: {team}                               | Vantagem: {team}                              |
| `match.advantage_short`                | V                                                  | AD                                              | V                                             |
| `match.golden_point`                   | Punto de oro                                       | Golden point                                    | Ponto de ouro                                 |
| `match.tie_break`                      | Tie-break                                          | Tie-break                                       | Tie-break                                     |
| `match.match_tie_break`                | Super tie-break                                    | Match tie-break                                 | Super tie-break                               |
| `match.finished`                       | Partido finalizado                                 | Match finished                                  | Partida finalizada                            |
| `match.no_active`                      | Sin partido activo                                 | No active match                                 | Sem partida ativa                             |
| `match.final_result`                   | Resultado final                                    | Final result                                    | Resultado final                               |
| `match.unknown_score`                  | Marcador no disponible                             | Score unavailable                               | Placar indisponível                           |
| `sync.ready`                           | Sincronizado                                       | Synchronized                                    | Sincronizado                                  |
| `sync.stale`                           | Marcador sin actualizar                            | Score out of date                               | Placar desatualizado                          |
| `sync.unavailable`                     | Sin sincronización                                 | Sync unavailable                                | Sincronização indisponível                    |
| `sync.resyncing`                       | Sincronizando…                                     | Synchronizing…                                  | Sincronizando…                                |
| `mode.remote_only`                     | Solo mando · Sin marcador                          | Remote only · No score                          | Só controle · Sem placar                      |
| `mode.synchronized`                    | Marcador sincronizado                              | Synchronized scoreboard                         | Placar sincronizado                           |
| `connection.bluetooth`                 | Bluetooth                                          | Bluetooth                                       | Bluetooth                                     |
| `connection.ble_connected`             | Bluetooth conectado                                | Bluetooth connected                             | Bluetooth conectado                           |
| `connection.pair`                      | Emparejar                                          | Pair                                            | Emparelhar                                    |
| `connection.connected`                 | Conectado                                          | Connected                                       | Conectado                                     |
| `connection.disconnected`              | Desconectado                                       | Disconnected                                    | Desconectado                                  |
| `connection.pairing`                   | Emparejando…                                       | Pairing…                                        | Emparelhando…                                 |
| `connection.connecting`                | Conectando…                                        | Connecting…                                     | Conectando…                                   |
| `connection.reconnecting`              | Reconectando…                                      | Reconnecting…                                   | Reconectando…                                 |
| `connection.pairing_instructions`      | Abre Ajustes > Bluetooth en el iPad                | Open Settings > Bluetooth on the iPad           | Abra Ajustes > Bluetooth no iPad              |
| `connection.pairing_success`           | Dispositivo emparejado                             | Device paired                                   | Dispositivo emparelhado                       |
| `connection.pairing_failed`            | No se pudo emparejar                               | Pairing failed                                  | Não foi possível emparelhar                   |
| `connection.pairing_timeout`           | Tiempo de emparejamiento agotado                   | Pairing timed out                               | Tempo de emparelhamento esgotado              |
| `connection.error`                     | Error de conexión                                  | Connection error                                | Erro de conexão                               |
| `connection.forget`                    | Olvidar dispositivo                                | Forget device                                   | Esquecer dispositivo                          |
| `connection.forget_confirm`            | ¿Olvidar este dispositivo?                         | Forget this device?                             | Esquecer este dispositivo?                    |
| `connection.forget_ipad`               | Olvida también el dispositivo en el iPad           | Also forget the device on the iPad              | Esqueça também o dispositivo no iPad          |
| `connection.session_code_title`        | Código de sesión                                   | Session code                                    | Código da sessão                              |
| `connection.session_code_hint`         | Introduce este código en el iPad                   | Enter this code on the iPad                     | Digite este código no iPad                    |
| `connection.session_code_enter_hint`   | Introduce el código del iPad                       | Enter the code from the iPad                    | Digite o código do iPad                       |
| `feedback.pending`                     | Procesando…                                        | Processing…                                     | Processando…                                  |
| `feedback.waiting_confirmation`        | Confirma en el iPad                                | Confirm on the iPad                             | Confirme no iPad                              |
| `feedback.waiting_confirmation_detail` | Esperando confirmación en el iPad                  | Waiting for confirmation on the iPad            | Aguardando confirmação no iPad                |
| `feedback.checking_status`             | Comprobando estado…                                | Checking status…                                | Verificando status…                           |
| `feedback.applied`                     | Marcador actualizado                               | Score updated                                   | Placar atualizado                             |
| `feedback.rejected`                    | No aplicado                                        | Not applied                                     | Não aplicado                                  |
| `feedback.sent`                        | Comando enviado                                    | Command sent                                    | Comando enviado                               |
| `feedback.not_sent`                    | No enviado                                         | Not sent                                        | Não enviado                                   |
| `feedback.uncertain`                   | Comprueba el marcador                              | Check the score                                 | Confira o placar                              |
| `feedback.busy`                        | Espera…                                            | Wait…                                           | Aguarde…                                      |
| `confirm.cross_boundary`               | Esta corrección modifica un juego o set finalizado | This correction changes a completed game or set | Esta correção altera um game ou set concluído |
| `confirm.completed_match`              | Esta corrección modifica un partido finalizado     | This correction changes a completed match       | Esta correção altera uma partida finalizada   |
| `confirm.other`                        | Confirma la acción en el iPad                      | Confirm the action on the iPad                  | Confirme a ação no iPad                       |
| `error.no_eligible_point`              | No hay puntos que quitar                           | No point to remove                              | Não há ponto para remover                     |
| `error.not_allowed`                    | Acción no permitida                                | Action not allowed                              | Ação não permitida                            |
| `error.stale_revision`                 | El marcador ha cambiado                            | The score has changed                           | O placar mudou                                |
| `error.invalid_history`                | No se puede corregir el historial                  | Cannot correct match history                    | Não é possível corrigir o histórico           |
| `error.persistence_failed`             | No se pudo guardar el marcador                     | Could not save the score                        | Não foi possível salvar o placar              |
| `error.wrong_session`                  | Sesión no válida                                   | Invalid session                                 | Sessão inválida                               |
| `error.wrong_match`                    | El partido ha cambiado                             | The match has changed                           | A partida mudou                               |
| `error.busy`                           | Hay otra acción pendiente                          | Another action is pending                       | Há outra ação pendente                        |
| `error.no_active_match`                | Sin partido activo                                 | No active match                                 | Sem partida ativa                             |
| `error.remote_disabled`                | Mando desactivado en el iPad                       | Remote control disabled on iPad                 | Controle desativado no iPad                   |
| `error.ineligible_context`             | Abre el marcador en el iPad                        | Open the scoreboard on iPad                     | Abra o placar no iPad                         |
| `error.match_finished`                 | El partido ha terminado                            | The match is finished                           | A partida terminou                            |
| `error.match_finalized`                | El resultado ya no se puede modificar              | The result can no longer be changed             | O resultado não pode mais ser alterado        |
| `error.confirmation_declined`          | Confirmación rechazada en el iPad                  | Confirmation declined on iPad                   | Confirmação recusada no iPad                  |
| `error.confirmation_cancelled`         | Confirmación cancelada                             | Confirmation cancelled                          | Confirmação cancelada                         |
| `error.confirmation_expired`           | Confirmación caducada                              | Confirmation expired                            | Confirmação expirada                          |
| `error.invalid_action`                 | Acción no válida                                   | Invalid action                                  | Ação inválida                                 |
| `error.protocol_mismatch`              | Versiones incompatibles                            | Incompatible versions                           | Versões incompatíveis                         |
| `error.generic`                        | No se pudo aplicar la acción                       | Could not apply the action                      | Não foi possível aplicar a ação               |
| `control.dim`                          | Atenuar                                            | Dim                                             | Escurecer                                     |
| `control.dimmed`                       | Pantalla atenuada                                  | Display dimmed                                  | Tela escurecida                               |
| `control.wake_hint`                    | Toca para activar la pantalla                      | Tap to wake the display                         | Toque para despertar a tela                   |
| `control.asleep`                       | Pantalla en reposo                                 | Display asleep                                  | Tela em repouso                               |
| `control.locked`                       | Mando bloqueado                                    | Controls locked                                 | Controle bloqueado                            |
| `control.enable`                       | Habilitar                                          | Enable                                          | Habilitar                                     |
| `control.lock`                         | Bloquear                                           | Lock                                            | Bloquear                                      |
| `control.unlock`                       | Desbloquear                                        | Unlock                                          | Desbloquear                                   |
| `control.hold_to_unlock`               | Mantén para desbloquear                            | Hold to unlock                                  | Segure para desbloquear                       |
| `control.armed`                        | Mando habilitado                                   | Controls enabled                                | Controle habilitado                           |
| `battery.unavailable`                  | Batería no disponible                              | Battery unavailable                             | Bateria indisponível                          |
| `battery.low`                          | Batería baja                                       | Low battery                                     | Bateria fraca                                 |
| `battery.percent`                      | {percent}%                                         | {percent}%                                      | {percent}%                                    |
| `settings.title`                       | Ajustes                                            | Settings                                        | Configurações                                 |
| `settings.language`                    | Idioma                                             | Language                                        | Idioma                                        |
| `settings.brightness`                  | Brillo                                             | Brightness                                      | Brilho                                        |
| `settings.dim_brightness`              | Brillo atenuado                                    | Dim brightness                                  | Brilho reduzido                               |
| `settings.dim_timeout`                 | Tiempo hasta atenuar                               | Dim timeout                                     | Tempo até escurecer                           |
| `settings.sleep_timeout`               | Tiempo hasta reposo                                | Sleep timeout                                   | Tempo até repouso                             |
| `settings.connection`                  | Conexión                                           | Connection                                      | Conexão                                       |
| `settings.mode`                        | Modo de control                                    | Control mode                                    | Modo de controle                              |
| `settings.mode_synchronized`           | Sincronizado                                       | Synchronized                                    | Sincronizado                                  |
| `settings.mode_remote_only`            | Solo mando                                         | Remote only                                     | Só controle                                   |
| `settings.mode_hint`                   | Elige cómo controlar el marcador                   | Choose how to control the score                 | Escolha como controlar o placar               |
| `settings.mode_switch_confirm`         | ¿Cambiar el modo de control?                       | Switch control mode?                            | Alterar o modo de controle?                   |
| `settings.mode_switching`              | Cambiando modo…                                    | Switching mode…                                 | Alterando modo…                               |
| `settings.mode_switch_failed`          | No se pudo cambiar el modo                         | Could not switch mode                           | Não foi possível alterar o modo               |
| `settings.mode_switch_uncertain`       | Comprueba el marcador antes de cambiar             | Check the score before switching                | Confira o placar antes de alterar             |
| `settings.mode_unavailable`            | Modo no disponible                                 | Mode unavailable                                | Modo indisponível                             |
| `settings.firmware_version`            | Versión de firmware                                | Firmware version                                | Versão do firmware                            |
| `settings.about`                       | Acerca de                                          | About                                           | Sobre                                         |
| `settings.haptics`                     | Vibración                                          | Vibration                                       | Vibração                                      |
| `settings.save_failed`                 | No se pudo guardar                                 | Could not save                                  | Não foi possível salvar                       |
| `settings.seconds`                     | {seconds} s                                        | {seconds} s                                     | {seconds} s                                   |
| `settings.minutes`                     | {minutes} min                                      | {minutes} min                                   | {minutes} min                                 |
| `settings.percent`                     | {percent}%                                         | {percent}%                                      | {percent}%                                    |
| `settings.never`                       | Nunca                                              | Never                                           | Nunca                                         |
| `common.cancel`                        | Cancelar                                           | Cancel                                          | Cancelar                                      |
| `common.confirm`                       | Confirmar                                          | Confirm                                         | Confirmar                                     |
| `common.back`                          | Atrás                                              | Back                                            | Voltar                                        |
| `common.retry`                         | Reintentar                                         | Retry                                           | Tentar novamente                              |
| `common.ok`                            | Aceptar                                            | OK                                              | OK                                            |
| `common.unavailable`                   | No disponible                                      | Unavailable                                     | Indisponível                                  |
| `startup.loading`                      | Iniciando…                                         | Starting…                                       | Iniciando…                                    |
| `startup.failed`                       | Error de inicio                                    | Startup failed                                  | Falha na inicialização                        |
| `startup.hardware_error_code`          | Código de error: {code}                            | Error code: {code}                              | Código de erro: {code}                        |
| `locale.es_ES`                         | Español                                            | Español                                         | Español                                       |
| `locale.en`                            | English                                            | English                                         | English                                       |
| `locale.pt_BR`                         | Português (Brasil)                                 | Português (Brasil)                              | Português (Brasil)                            |
| `settings.mode_automatic`              | Automático                                         | Automatic                                       | Automático                                    |
| `settings.mode_automatic_hint`         | Priorizar sincronización                           | Prefer synchronization                          | Priorizar sincronização                       |
| `settings.mode_effective`              | Conexión activa                                    | Active connection                               | Conexão ativa                                 |
| `settings.mode_sync_hint`              | App nativa · Bluetooth LE                          | Native app · Bluetooth LE                       | App nativo · Bluetooth LE                     |
| `settings.mode_hid_hint`               | PWA · Teclado Bluetooth                            | PWA · Bluetooth keyboard                        | PWA · Teclado Bluetooth                       |
| `connection.native_instructions`       | Abre la app nativa en el iPad y conecta el reloj   | Open the native iPad app and connect the watch  | Abra o app nativo no iPad e conecte o relógio |
| `connection.discovering_native`        | Buscando app nativa…                               | Looking for native app…                         | Buscando app nativo…                          |
| `connection.native_not_found`          | No se encontró la app nativa                       | Native app not found                            | App nativo não encontrado                     |
| `connection.use_remote_only`           | Usar solo mando                                    | Use remote only                                 | Usar só controle                              |
| `connection.verify_pwa`                | Abre la PWA y comprueba el marcador                | Open the PWA and check the score                | Abra a PWA e confira o placar                 |
| `connection.native_available`          | App nativa disponible                              | Native app available                            | App nativo disponível                         |
| `connection.bluetooth_off`             | Activa Bluetooth en el iPad                        | Enable Bluetooth on the iPad                    | Ative o Bluetooth no iPad                     |
| `connection.permission_denied`         | Permiso Bluetooth denegado                         | Bluetooth permission denied                     | Permissão Bluetooth negada                    |
| `connection.authenticating`            | Autenticando…                                      | Authenticating…                                 | Autenticando…                                 |
| `connection.no_watch_found`            | No se encontró el reloj                            | Watch not found                                 | Relógio não encontrado                        |
| `connection.select_watch`              | Selecciona el reloj                                | Select the watch                                | Selecione o relógio                           |
| `connection.switch_required`           | Cambia el modo en Ajustes                          | Change mode in Settings                         | Altere o modo em Configurações                |
| `connection.no_active_connection`      | Sin conexión activa                                | No active connection                            | Sem conexão ativa                             |

Use named typed placeholders for variable values, with identical placeholder sets across locales. Never concatenate sentence fragments to form grammar; use complete translated messages. Keep formatting deterministic and bounded; no untrusted printf format strings. Version numbers, BLE name and action keys remain stable. Localize `AD` display via `match.advantage_short`, preserve canonical token on wire. Dynamic team names are never message keys; validate/trim and use localized stable A/B fallback on missing/unsupported characters. For every NACK reason and confirmation reason use §13.5 mapping, including generic fallback for unknown reason; unknown outcome remains uncertainty. Never render remote free-form prose or raw identifiers. React reuses its own locale infrastructure and maps the same semantics independently; HID does not convey reason. Use complete messages for dynamic fields; test placeholder expansion, name length and font glyphs. All new discovered screens/states require additional keys in all three catalogs. No claim this covers unseen design artifacts.

### 18.4 Fonts, encoding and display constraints

Use UTF-8 source/catalogs and verify selected LVGL configuration uses UTF-8. Select a suitably licensed font with Latin glyphs, e.g. a compatible Montserrat/Noto Sans subset after measuring actual size. Include ASCII printable text, Latin-1 accents, required Latin Extended-A characters if used, and punctuation/icons actually referenced (e.g. ñ, Ñ, ç, Ç, ã, õ, á, é, í, ó, ú, ü, â, ê, ô, ¿, ¡, …). Do not assume LVGL's default built-in font covers all. Normalize catalogs to NFC; derive exact required Unicode code points from catalog strings and dynamic UI text. Generate LVGL C font assets with pinned converter (e.g. lv_font_conv), selected sizes/weights and BPP. Keep license notices; no network font requests. Use LVGL symbols only when corresponding font glyph is verified. For each configured text style, ensure required glyphs available in font or configured fallback. Test text rendering, not merely code point validity.

Use responsive LVGL flex/grid sizing, wrapping where appropriate, adequate vertical space, and short labels reviewed in all languages. Maintain large touch targets; no shrinking critical labels to unreadable sizes. At 410 × 502, check connection screens, settings, pairing timeout/errors, dimmed/asleep/armed screens, low battery, confirmation dialogs, all score tags/history, rejection reasons and uncertain-send feedback. A longer translation may reflow but must not overlap controls or alter their semantic order. Screenshot baseline per locale and state; compare host and physical display manually. Record font asset sizes, binary/partition fit, peak heap and rendering latency before G4. Do not promise resource usage until measured.

### 18.5 Locale preference lifecycle and recovery

Store `locale` as stable string in app settings namespace; schema v5 as in section 9. Missing value/unknown locale -> Spanish, preserve valid brightness, dim/sleep timers and bond. NVS load/save through ISettingsStore, with host fake implementing same semantics. On change, update in-memory selection, refresh UI on LVGL owner thread and attempt persistence using bounded/asynchronous work where necessary. If save fails, display localized warning; chosen locale may remain session-only and reboot uses last durable setting. Do not claim persistence. Reset language preference explicitly to Spanish, separate from removing Bluetooth bond. Never erase all NVS on locale failure.

Sequence: operator opens settings -> disarm/cancel touch -> select supported locale -> finish neutral HID release if needed -> update locale -> refresh view -> save -> show any save failure -> remain disarmed. No action emitted as a consequence of language selection; require explicit rearm. Connection stays active unless independent transport failure occurs.

### 18.6 Localization deliverables and gate

WP-12 delivers catalog schema, complete catalogs, generator, font generation inputs, validation script, typed lookup tests, settings migration tests and localization developer guide. WP-04 integrates all screens and host screenshot coverage. WP-07 validates NVS and target fonts. WP-02 localizes new React controls through its discovered conventions. WP-08 integrates catalog/font/size checks; WP-09 reviews actual hardware. Suggested command interface (implement in bootstrap): `cmake --build --preset host-debug --target i18n-check` and ordinary CTest. CI must detect a deliberately removed key, mismatched placeholder and unsupported glyph in negative tests. The selected language does not alter any BLE report, React keyboard event or sync protocol field. Include both UI modes and all correction, session, stale, pending confirmation, rejection reasons, score tags/history and display-state labels in catalog/font/layout gates. Assert mapping coverage of NACK and confirmation reason enums and unknown fallback, compare both document inventories and starter JSON; do not use literal protocol code as user text. The documents, source code identifiers, commit messages and engineering logs use English; user-facing texts use selected locale.

## 19. Revision and traceability notes (v1.7)

- All previous test IDs T-01–35, ADR-001–012 and WP-00–15 remain. Updated their scope where necessary. Tests T-27–35, ADR-011/012 and WP-13–15 were introduced in v1.2. Version 1.3 retains those IDs and adds T-36–43, ADR-013–015 and the PRD requirements SYNC-08–10, I18N-07, UI-05, DISP-01–03. Existing work packages expanded without changing IDs. Settings schema v3 and sync protocol v3 are independently versioned; HID v2 unchanged.
- v1.2 supersedes the three-command HID proposal; no backward-compatible automatic negotiation is assumed. The React and watch contract must be released together, and old U is not mapped to team removal.
- v1.3 accepts the supplied image as main-screen reference, not a final full-state design specification; replace primary Lock with Dim. 300 s sleep, 15% dim brightness, confirmation expiry and status deadlines are proposed defaults to validate. No actual firmware or React source changed.
- v1.4 retains all previous requirement/test/ADR/work-package IDs, adds UI-06/07, I18N-08, T-44–48 and ADR-016; expands existing work packages. Product owner accepted stacked layout and waived alternatives. Settings mode selection/history, locked footer, 900 ms hold, name ellipsis and revised catalogs supersede prior unspecified details. No change to sync v3, HID v2 or settings schema v3 at v1.4.
- The correction algorithm, dual BLE coexistence, security and remaining detailed visual design remain subject to discovery, design review and physical validation. This revision is specification work only: React source, exact watch revision and actual iPad testing were unavailable. No firmware built or device tested.

- v1.5: all previous IDs retained; adds ADR-017 and T-49/50, extends SYNC-06/UI-07 acceptance and existing work packages. Settings schema v4 persists preferredMode; sync v3 and HID v2 unchanged. Explicit local mode-switch events and verification dialog, canonical stale-history text, §18.2 key inventory refreshed.
- v1.6: product-approved full-screen save failure and persistence-only Retry; ADR-018 and T-51 added, SYNC-06 and existing work packages expanded; T-23 restricted to locale behavior, T-50 owns v1–v3 to v4 migration; §10.5 heading updated. All previous identifiers retained; settings v4, sync v3 and HID v2 unchanged.

- v1.7: ADR-019/020, T-52–55, REACT-10 and SYNC-11/12; all earlier IDs preserved. Bluetooth-only PWA HID and native Capacitor GATT, Automatic preference, settings v5, logical sync v3 plus BLE framing v1. Hardware and existing React source not yet available for validation; G0/G4 remain evidence gates.
