# Plan PBW-118 — Correct a team's score transactionally

AFK slice 05. Depends on PBW-115 (Done), PBW-114 decisions (`watch/docs/discovery/PBW-114-correction-offline-boundaries.md` §4).

## Scope decision (approved by user)

Approved plan row 05 and PBW-114 §4 govern over the stale Linear AC wording: the watch A−/B− path IS manual team undo (`session.undoScoreActionForTeam`). No new rejection for finished/archived/post-Continue; no invalid-history guard; no confirmation. Rejection-without-mutation applies to: no eligible point and failed write. Linear AC 3 is updated to match.

## Finding

`undoScoreActionForTeam` already implements the behavior (`src/lib/current-match/session.ts`). PBW-114 characterized it in-memory. Missing for this slice: contract-level tests with exact persisted records after reload (T-02/27/28), both teams, tie-break B−, rapid serialized input, failed write + reload, manual/remote concurrency. No production change expected; change production only if a test exposes a real defect.

## AC → evidence

| Criterion                                                               | Evidence                                                                                       |
| ----------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------- |
| 15–15: A− → 0–15; B− removes only B's latest eligible point             | `test/current-match/team-correction.test.ts`: both teams, exact persisted actions + projection |
| Cross-game/set/tie-break replay preserves ordered retained events       | same file, fixtures crossGame/crossSet/tiebreak, both teams, persisted order asserted          |
| No eligible point, failed write leave score/history unchanged           | same file: nothing persisted; rejected write leaves snapshot and stored record identical       |
| Finished/archived/post-Continue = manual undo parity (no new rejection) | same file: parity assertion vs `undoScoreAction`-equivalent manual path                        |
| Reload + concurrent manual actions consistent                           | same file: persist → hydrate → new session equals pre-reload; rapid mixed calls serialized     |

No UI or browser-observable change → no E2E.
