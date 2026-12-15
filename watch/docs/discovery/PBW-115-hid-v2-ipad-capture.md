# PBW-115 — prove and freeze HID v2 on iPad (capture protocol and results)

Covers REACT-01, REACT-02, REACT-05, WATCH-05/07/08, SIM-04, NFR-09; WP-00/01; T-01/16/29. Contract: `watch/contracts/hid-v2.json` (+ `hid_v2_fixtures.h`), checked by `test/watch/hid-v2-contract.test.ts`. Tool: `watch/tools/hid-capture/index.html`. No production `src/` change.

Status vocabulary: **PASS**, **FAIL**, **BLOCKED** (reason given), **NOT RUN**. Nothing below is inferred; Simulator rows are labeled **SIMULATOR** (Mac keyboard, not Bluetooth HID) and never count as real-iPad evidence.

## 1. Frozen contract (summary)

| Action           | C++ enum       | Usage (page 0x07) | DOM `event.code` | Down report (8 B)         |
| ---------------- | -------------- | ----------------- | ---------------- | ------------------------- |
| `ADD_POINT_A`    | `AddPointA`    | 0x04              | `KeyA`           | `00 00 04 00 00 00 00 00` |
| `REMOVE_POINT_A` | `RemovePointA` | 0x14              | `KeyQ`           | `00 00 14 00 00 00 00 00` |
| `ADD_POINT_B`    | `AddPointB`    | 0x05              | `KeyB`           | `00 00 05 00 00 00 00 00` |
| `REMOVE_POINT_B` | `RemovePointB` | 0x1A              | `KeyW`           | `00 00 1A 00 00 00 00 00` |

Release: `00 00 00 00 00 00 00 00`. Rules: map by `event.code`; no modifiers, auto-repeat or IME; one intention per unmodified press; legacy global Undo `U` not mapped; no ACK or business response. Legacy aliases in `src/lib/input/keyboard-aliases.ts` are unchanged and are not part of the HID mapping. A fallback to `event.key` needs real-layout evidence (§3) and a contract update.

The contract is "frozen" in the repo; it is **proven** only when the real-iPad rows in §5 pass.

## 2. Capture tool

`watch/tools/hid-capture/index.html` is standalone (no build step, inline JS). Per event it logs `code`, `key`, `location`, ctrl/meta/alt/shift, `repeat`, `isComposing`, `keyCode`, plus `document.hasFocus()`, `visibilityState`, the active element, window focus/blur, visibility, pageshow/pagehide and composition events, with a timestamp and a free-text note. Header shows `display-mode`, `navigator.standalone`, `userAgent` and languages. **Copy JSON** / **Download JSON** export the whole trace (`{tool, contract, env, trace[]}`).

Serve the directory over HTTPS or a LAN HTTP host reachable from the iPad (Add to Home Screen works from any URL; `manifest.webmanifest` is included):

```sh
cd watch/tools/hid-capture && python3 -m http.server 8765 --bind 0.0.0.0
# iPad Safari: http://<mac-lan-ip>:8765/index.html
```

## 3. Protocol (real iPad + Bluetooth keyboard)

Record first: iPad model, iPadOS version, keyboard model, keyboard layout(s), pairing method, and (when available) the watch firmware build. For each step use the **Label** field, press the keys, then **Copy/Download JSON** and attach the trace (name: `PBW-115-<step>-<surface>.json`).

**A. Surfaces.** Run steps B–G once in **Safari (browser tab)** and once in the **installed PWA** (Share → Add to Home Screen, launch from the icon; confirm the header shows `display-mode: standalone`).

**B. Baseline.** Tap the pad, press A, Q, B, W once each (about 1 s apart). Expect one `keydown` + one `keyup` each with the contract `code`, `repeat=false`, all modifiers false, `isComposing=false`.

**C. Layouts.** Repeat B with US, Spanish (ES), Portuguese (BR) and a non-Latin or AZERTY layout if available. Record `code` **and** `key` per physical position. Contract holds if `code` equals the table above for the same HID usage; any layout where `code` differs is FAIL for that layout (contract update required).

**D. No-focus-target.** With nothing tapped (active element `body`), press A/Q/B/W. Record whether the window listener still receives events (`hasFocus`, `activeElement`).

**E. Shortcuts and conflicts.** Press each key with the iPad's system shortcuts present (Cmd, Ctrl, Option, Globe held) and also unmodified while Safari's address bar or a text field is focused. Record any key swallowed by iPadOS/Safari, any `keydown` without `keyup`, and any key that triggers a system action.

**F. Repeat and rapid press.** Hold each key for 1.5 s (expect `repeat=true` events that the contract ignores). Press 10 times quickly. Record counts and timing (down/up interval).

**G. IME / composition.** Enable a Japanese/Chinese/Korean keyboard, press the keys, and record `isComposing`, `compositionstart/end`, `key === 'Process'`. Contract ignores composing events.

**H. Lifecycle.** With the page open: switch to another app and back, lock/unlock, let Auto-Lock trigger (shortest setting, then default), toggle keyboard Bluetooth off/on. Record `visibilityState`, `hasFocus`, and whether keys work again without a tap. Document the foreground / awake requirement (ARCHITECTURE: no locked-iPad reception).

**I. Watch (WATCH-05/07/08, SIM-04, when the watch exists).** Repeat B and F with the watch as the keyboard. Confirm one `keydown`/`keyup` pair per watch action, neutral release after each, and no extra events after reconnect.

## 4. Simulator run (2026-12-15) — SIMULATOR evidence only

Environment: Xcode 27.2, iPad Pro 11-inch (M5) simulator, iOS 26.4.1, macOS 27.0.1, Safari 26.4 (UA `Macintosh; Intel Mac OS X 10_15_7`, `lang en-US`). Page served from `python3 -m http.server` on `127.0.0.1:8765`, opened with `xcrun simctl openurl`.

| Check                                           | Result      | Detail                                                                                                                                                                                                                                                        |
| ----------------------------------------------- | ----------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Capture page loads in Simulator Safari          | PASS        | Header shows `display-mode: browser`, `navigator.standalone=false`; `pageshow` logged with `hasFocus=false`, `visibilityState=visible`, `activeElement=body`. Screenshot: `evidence/PBW-115-simulator-capture-page-loaded.jpg`.                               |
| A/Q/B/W key events via osascript                | **BLOCKED** | `osascript` → System Events keystroke failed: "osascript is not allowed to send keystrokes (1002)". The terminal host lacks macOS Accessibility permission. No keys were sent; no key trace exists. Grant Accessibility to the host app and rerun to proceed. |
| Add to Home Screen / installed PWA in Simulator | BLOCKED     | Share-sheet UI interaction needs the same blocked input automation; not attempted.                                                                                                                                                                            |

Simulator was shut down afterwards and the local server stopped. Even when unblocked, these rows are SIMULATOR (Mac keyboard) and cannot substitute for §5.

## 5. Real-iPad results (captured 2026-12-15)

Environment (from traces): iPad Safari UA `Macintosh; Intel Mac OS X 10_15_7 … Version/17.14` (iPadOS desktop-class UA; **not** usable to detect iPad), `platform MacIntel`, language `en-GB`, viewport 768×921 (Safari) / 768×1004 (installed PWA, `display-mode: standalone`, `navigator.standalone=true`). iPad model, iPadOS version, keyboard model and pairing method were not recorded: **to be added by the operator** (NFR-09 requires them).

File names do not always match the step: the trace `note` field is authoritative.

| File                | Actual content (note)                                |
| ------------------- | ---------------------------------------------------- |
| `B-pwa`             | B baseline, PWA                                      |
| `C-safari`          | B baseline, Safari                                   |
| `B-safari`, `C-pwa` | "C layout(s)": five presses of `B` only              |
| `D-pwa`             | D no-focus, PWA                                      |
| `F-safari`          | D no-focus, Safari                                   |
| `D-safari`, `F-pwa` | F repeat/rapid, Safari / PWA                         |
| `G-pwa`             | F repeat plus app-switch/lock lifecycle events (PWA) |
| `E-safari`, `E-pwa` | E shortcuts                                          |
| `G-safari`          | "G IME" label; no composition events recorded        |
| `H-safari`, `H-pwa` | H lifecycle                                          |

### 5.1 Observations

- **Baseline (B/D):** Safari and installed PWA each produced exactly one `keydown` + one `keyup` for A, Q, B, W with `code` `KeyA/KeyQ/KeyB/KeyW`, `key` a/q/b/w, no modifiers, `repeat=false`, `isComposing=false`, `hasFocus=true`, `visible`. Events reach the window listener with `activeElement=body` (no focused control needed).
- **Layout:** only `en-GB` was recorded and the layout names were not logged. `code` was stable (`KeyB` ×5). Other layouts (ES, PT-BR, AZERTY) are **not evidenced**.
- **Repeat/rapid (F):** holding a key yields `repeat=true` `keydown` events (Safari 29 of 67, PWA 25 of 58 keydowns) with no matching `keyup`; non-repeat `keydown`s are 9–10 per key for the ten rapid presses. Repeats are cleanly distinguishable by `repeat`, so the contract rule (ignore repeat) holds. Counts of 9 (not 10) for A and W in Safari mean an operator miscount or a missed press: not investigated.
- **Modifiers (E):** Cmd, Ctrl and Alt each set the matching flag on the following key. **Alt changes `key` but not `code`** (`KeyW` → `∑`, `KeyA` → `å`), which confirms mapping by `code`, not `key`. Under **Cmd** chords the letter `keydown` arrives but its `keyup` does not (Safari `Cmd+B`: 2 keydown, 0 keyup; PWA `Cmd+A`, `Cmd+B`: no keyup): iPadOS swallows keyup in command chords, so the mapper must never wait for keyup and must reject `metaKey`. Whether any chord triggered a system action was not recorded.
- **Lifecycle (H):** on app switch/lock, `window-blur`, `visibilitychange→hidden`, `hasFocus=false` are logged; after return `window-focus` + `visible` and **A/B/Q/W work again without a tap** in both Safari and PWA. In `G-pwa` `pagehide`/`pageshow` also fire on the PWA while `visibilityState=hidden`. No key events were received while hidden. **Auto-Lock was not identifiable** in the traces (hidden spans of 1.6–7 s in H; 24–26 s in `G-pwa` may be a lock, unlabeled): Auto-Lock timing stays NOT RUN until confirmed.
- **IME (G):** no composition events, `isComposing=true` or `key==='Process'` were captured (only Latin presses incl. a stray `S`): IME is **NOT RUN**.

### 5.2 Results by requirement

| ID                    | Check                                                                      | Surface                         | Status  | Evidence / note                                                                                     |
| --------------------- | -------------------------------------------------------------------------- | ------------------------------- | ------- | --------------------------------------------------------------------------------------------------- |
| REACT-01 / NFR-09     | A/Q/B/W keydown/keyup with contract `code`, unmodified                     | Real iPad Safari, BT keyboard   | PASS    | `C-safari`, `F-safari` (device/keyboard metadata still to be recorded)                              |
| REACT-01 / NFR-09     | Same                                                                       | Real iPad installed PWA         | PASS    | `B-pwa`, `D-pwa` (`display-mode: standalone`)                                                       |
| REACT-01 / NFR-09     | Same                                                                       | Simulator Safari (Mac keyboard) | BLOCKED | Accessibility permission for osascript (§4)                                                         |
| REACT-01              | Layouts: US / ES / BR / other, `code` stable                               | Real iPad                       | NOT RUN | Only `en-GB` evidenced (`code` stable); other layouts not captured                                  |
| REACT-01              | Events reach window listener with no focused element                       | Real iPad Safari + PWA          | PASS    | `activeElement=body`, `hasFocus=true`                                                               |
| REACT-01              | System shortcuts / modifiers / conflicts recorded                          | Real iPad Safari + PWA          | PASS    | `E-*`: flags set; Alt alters `key` not `code`; Cmd chords lose `keyup`; system actions not recorded |
| REACT-05 / T-16       | Repeat events present and ignorable; rapid press = one intention per press | Real iPad Safari + PWA          | PASS    | `D-safari`, `F-pwa`: `repeat=true` flagged; rapid presses are separate non-repeat events            |
| REACT-05 / T-16       | `repeat`, modifiers, composing rejected by reference mapper                | Node unit (`test/watch`)        | PASS    | `hid-v2-contract.test.ts`                                                                           |
| T-29                  | IME / composition events ignored                                           | Real iPad                       | NOT RUN | No composition events captured; mapper rejection covered by unit test (PASS)                        |
| T-01                  | Mapping A+/A−/B+/B− by `code`; `U` and legacy aliases unmapped             | Node unit                       | PASS    | 25 tests: JSON, header sync, reports, rejection, aliases                                            |
| WATCH-07 / WATCH-08   | One down/up pair per action, neutral release                               | Contract fixture                | PASS    | Reports and release frozen in JSON/header                                                           |
| WATCH-07 / WATCH-08   | Same on real watch + iPad                                                  | Real iPad + watch               | NOT RUN | Hardware not available; §3 I                                                                        |
| SIM-04                | Simulator mock HID uses the same fixtures                                  | Simulator target                | NOT RUN | No simulator target yet                                                                             |
| NFR-09                | Background / app-switch / lock-unlock recovery                             | Real iPad Safari + PWA          | PASS    | `H-*`: focus returns, keys work without a tap                                                       |
| NFR-09                | Auto-Lock at shortest and default timeout                                  | Real iPad                       | NOT RUN | Not identifiable in traces                                                                          |
| AC2 (no business ACK) | No ACK / response / revision field in contract                             | Node unit                       | PASS    | `hid-v2-contract.test.ts`                                                                           |
| Legacy edge case      | `keyboard-aliases` behavior unchanged                                      | Node unit                       | PASS    | `getActionFromKey` assertions                                                                       |

## 6. Hand-off

- Contract unchanged: `code` mapping confirmed on iPadOS Safari and the installed PWA; no `event.key` fallback needed (Alt alters `key`, never `code`).
- Open real-device items: record iPad model, iPadOS and keyboard metadata; other layouts; IME; Auto-Lock (shortest and default); watch (§3 I).
- Optional: grant Accessibility to the terminal host and rerun §4 for SIMULATOR key traces.
