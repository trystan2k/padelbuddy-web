# Plan PBW-114 — Verify correction and offline boundaries

HITL discovery/characterization slice. No production change.

| Acceptance criterion                                                                | Evidence                                                                       |
| ----------------------------------------------------------------------------------- | ------------------------------------------------------------------------------ |
| Reproduce ordered replay, Continue, finalization/archive, PWA storage               | `test/current-match/correction-boundaries.characterization.test.ts`; report §1 |
| Record when retained history cannot replay and when authority confirmation triggers | report §2 (silent drop today; no scoring confirmation exists)                  |
| Agree fixtures for valid cross-game/set correction and finished/archived rejection  | report §3 fixtures + test `fixtures` table; product sign-off §4 pending        |

Report: `watch/docs/discovery/PBW-114-correction-offline-boundaries.md`
Device checks (T-06, iPad PWA offline): NOT RUN, needs hardware.
