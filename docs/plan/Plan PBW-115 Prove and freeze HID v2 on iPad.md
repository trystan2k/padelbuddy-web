# Plan PBW-115 — Prove and freeze HID v2 on iPad

HITL slice 02/20. Depends on PBW-114 (Done). No production `src/` change expected; no watch scoring engine.

## Decisions (user, 2026-12-15)

- Fixtures: single JSON source `watch/contracts/hid-v2.json`; C++ header `watch/contracts/hid_v2_fixtures.h` kept in sync by a TS test (no firmware tree yet).
- Capture: build standalone capture harness; run it in the Xcode iPad Simulator as **SIMULATOR** evidence. Real-iPad + real Bluetooth rows stay **NOT RUN**. PR is held until the user supplies real-iPad captures.

## AC → evidence

| Acceptance criterion                                                                                                                 | Implementation                                                                                                                                                                                                   | Test / evidence                                                                                                                                                          |
| ------------------------------------------------------------------------------------------------------------------------------------ | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| AC1 Capture real A/Q/B/W in Safari and installed PWA; record layout, focus, shortcuts, Auto-Lock                                     | `watch/tools/hid-capture/` standalone page (logs `code`, `key`, modifiers, `repeat`, `isComposing`, focus, visibility, layout); protocol + evidence report `watch/docs/discovery/PBW-115-hid-v2-ipad-capture.md` | Simulator traces (SIMULATOR); real Safari / PWA / Auto-Lock rows PASS/FAIL/BLOCKED/NOT RUN                                                                               |
| AC2 Freeze C++/TS fixtures A+/A−/B+/B−, one intention per unmodified press, neutral release; no global Undo mapping; no business ACK | `watch/contracts/hid-v2.json`, `watch/contracts/hid_v2_fixtures.h`, test-side TS reference mapper                                                                                                                | `test/watch/hid-v2-contract.test.ts`: JSON ↔ header sync, usages, 8-byte reports, neutral release, modifier/repeat/IME rejection, `U`/legacy keys unmapped, no ACK field |
| Existing legacy bindings (edge case)                                                                                                 | none                                                                                                                                                                                                             | test asserts legacy `keyboard-aliases` behavior unchanged                                                                                                                |

Traceability: REACT-01/02/05, WATCH-05/07/08, SIM-04, NFR-09; WP-00/01; T-01/16/29.

## Steps

1. Contract JSON + C++ header + TS contract test (fast gate).
2. Capture harness + protocol doc.
3. Simulator run (iPad sim, Safari; PWA if feasible); BLOCKED where not automatable.
4. Report with requirement links and status table.
