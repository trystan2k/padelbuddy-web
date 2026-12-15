# PWA watch remote — design handoff (slice 04, PBW-117)

Covers REACT-03/04/09, IPAD-UI-08, UI-01–06, I18N-06/08; WP-15; T-25/34/42. **Decision (product):** the current app is the source of truth. The watch reuses the existing Remote Controller configuration screen; no new opt-in, status chip or popover. Code adaptations are tracked in PBW-134.

## 1. Current app (documented in Pencil)

Frames in `docs/design/padelbuddyweb.pen` (page 1, y = 6720): `Setup Screen – Remote Configuration Modal` (en / es / pt) and `… Listening` (en), all marked "current app". Source: `src/components/SetupScreen/RemoteConfigurationModal.tsx`.

- Opened from Setup ("Setup remote" link beside the always-on, disabled "Remote Controller" toggle).
- Four rows: Score Team 1, Revert Team 1, Score Team 2, Revert Team 2. Click the key button, it shows "Listening…", the next key pressed is stored. A fixed media-button badge sits beside each key (single / double click). Footer: Clear, Reset Defaults, Cancel, Save.
- Stored in IndexedDB. Same key assigned twice clears the previous action.
- Keyboard and media listeners are always on in an active match. Legacy aliases (`a`, `d`, `1`, `2`, arrows, Home/End, PageUp/PageDown, `u`, `r`, Esc, Backspace, Delete) always apply.
- Pencil Setup frames still show an older "Remote Configuration" button; the app shows the toggle + link. Not changed here.

## 2. Using it for the watch

The watch sends A / Q / B / W (frozen HID v2, `watch/contracts/hid-v2.json`, by `event.code`). The user maps them in the existing screen by pressing each watch button while a row is "Listening…", or by typing the letters. Remapping is done on the iPad; the watch contract and firmware do not change. No UI redesign is needed.

| Item                                        | Result                                                                                |
| ------------------------------------------- | ------------------------------------------------------------------------------------- |
| Reuse capture + four rows                   | Yes                                                                                   |
| Opt-in per match, status chip, guard toasts | Dropped (not in current app); PRD REACT-03 and slice 06 acceptance must be reconciled |
| Fixed A/Q/B/W                               | Dropped; configurable via the modal                                                   |

Gaps and the minimal adaptation (PBW-134):

1. Capture stores `event.key` (layout-dependent) but HID v2 maps `event.code` → store `code` too, match by code, fall back to key for old configs.
2. No `repeat` / IME / dialog / hidden-document guards in `useInputHandler`.
3. 600 ms add buffer + double press = revert delays the first point and turns a fast double press into a revert → keyboard-bound adds immediate; media buttons unchanged.
4. Legacy aliases always active (`a` already adds team 1).

## 3. Accessibility and copy

Current modal already has a polite live region for "Press a button … to assign it to {action}" and `aria-pressed` on capture buttons; non-color cue is the "Listening…" label. Copy deltas: none required. Optional: mention the watch / Bluetooth keyboard in `setup.remoteConfig.description` in all three locales (not required for this slice).

## 4. Watch HID states review (score-free, layout retained)

Reviewed `watch/docs/design/ui-spec.md` §8 and PNG fixtures `remoteLocked`, `remote`, `remoteNotSent`, `remoteOff`, `verifyPwa` (es/en/pt samples) at the actual 410 × 502 grid.

- Stacked cards unchanged; A round badge / B square badge, purple / amber borders.
- Score-free: no score, games, sets, +1 or ACK in HID fixtures; strip reads `Remote only · No score` / `Solo mando · Sin marcador` / `Só controle · Sem placar`.
- Status not color-only: icon + words on every state.
- es-ES / en / pt-BR catalogs: identical 149 keys, matching placeholders (checked by script).
- The watch's `verifyPwa` text ("Open the PWA and check the score") still applies; the PWA gives no readiness signal.
- `watch/AGENTS.md` says 2× images; actual PNGs are 410 × 502 (plan wins).
- Not verified: LVGL rendering, physical legibility (slices 07, 11). Hardware: NOT RUN.

## 5. Open points

1. Done: PRD.md, PRD_iPad.md (REACT-03 and related), ARCHITECTURE.md (ADR-008), implementation-plan.md (slices 04, 06) and PBW-119 revised to the no-opt-in decision. Native sync (slice 13) keeps its own opt-in.
2. Decide whether to add a "Watch keys" preset button (not in scope).
