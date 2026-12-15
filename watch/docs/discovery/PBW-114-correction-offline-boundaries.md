# PBW-114 — correction and offline boundaries (discovery)

Covers CORR-01, REACT-08, NFR-06; WP-00/14; T-06/27/28. Evidence: `test/current-match/correction-boundaries.characterization.test.ts` (20 tests, all pass against unchanged production code). No production code changed.

## 1. Observed behavior

| Area               | Observation                                                                                                                                                                                                                                                                                                                                                                                                                      | Source                                    |
| ------------------ | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------- |
| History model      | Single IndexedDB record (key `current-match`) with `setup`, `actions[]`, `startedAt`, `finishedAt?`. Action = `{type:'score-point', teamId}` only. **No event id, timestamp, revision or setup snapshot per event.** `actionCount` is a derived replay counter, not a revision.                                                                                                                                                  | `persistence.ts`, `types.ts`              |
| Ordered replay     | State = `projectMatch(setup, actions)` folded from scratch. Deterministic. Serving, side switches, tie-break and set order are all derived from the ordered list.                                                                                                                                                                                                                                                                | `replay.ts`, `engine.ts`                  |
| Team removal today | `undoScoreActionForTeam` drops the latest `score-point` of that team (`findLastIndex`), replays, commits. Works across game, set and tie-break boundaries (fixtures below).                                                                                                                                                                                                                                                      | `helpers.ts`, `session.ts`                |
| Serialization      | Mutations queue in one promise chain; a failed write rejects, leaves the in-memory snapshot unchanged, queue keeps working. Order of manual vs remote calls = call order.                                                                                                                                                                                                                                                        | `session.ts` `enqueueMutation`            |
| Continue           | Replaces `setup` with `setCap: null` (uncapped) and keeps all actions; clears `finishedAt`; resets start so elapsed time is preserved. Irreversible. Only offered when `setCap !== null` and a winner exists.                                                                                                                                                                                                                    | `replay.ts` `continueMatch`, `session.ts` |
| Finalization       | Automatic on win (`finishedAt` set, UI navigates to finish route) or manual `finishMatch`. No confirmation step.                                                                                                                                                                                                                                                                                                                 | `session.ts`, `ActiveMatchScreen.tsx`     |
| Archive            | `saveMatchHistory` is fire-and-forget after the current-match write, only when `indexedDB` exists; failure → toast with retry. Never deleted or updated when a match is reopened.                                                                                                                                                                                                                                                | `session.ts`                              |
| Cold start         | `hydrateCurrentMatchStartup`: in-progress → `resume-required`; finished → `ready`; empty/schema-reset → `no-match`; invalid → `corrupt`. No guessed identity.                                                                                                                                                                                                                                                                    | `startup.ts`                              |
| Offline / PWA      | `public/sw.js`: precache `/index.html`, icon, manifest, `/` plus `precache-manifest.json` assets; navigation is network-first with cached `/index.html` fallback; same-origin static assets cache-first. Scoring, persistence and archive are 100 % local IndexedDB. **No backend, login or `fetch` in app code**, so no Internet blocker for REACT-08. Cache is versioned (`SW_VERSION`) and old caches are purged on activate. | `sw.js`, grep for `fetch(`                |
| Storage            | No `navigator.storage.persist()` call. Native (Capacitor) and PWA stores are separate origins/sandboxes.                                                                                                                                                                                                                                                                                                                         | grep                                      |

## 2. When retained history cannot replay, and what triggers confirmation

1. **Trailing points after a win** are accepted on decode (no admissibility validation) and silently ignored by replay (`actionCount < actions.length`). No error, no signal. Reachable only from a corrupted/hand-edited record because `scorePoint` refuses no-op points.
2. **Team removal itself never strands a later point** in the cases tested: removing an earlier point only moves later points left, and the matching result keeps every retained event. A retained event can only become inadmissible if the setup changes (Continue) _and_ the winner rule changes, i.e. replay of a history created under a different effective setup. Today that is silent.
3. **Existing authority confirmation: none for scoring.** The only confirmations in the app are the side-switch prompt (informational) and history delete (`window.confirm`). Team undo, manual undo, finish and Continue commit in one step. So "confirmation triggers" today = never; the design in ARCHITECTURE §7.4 (`AWAITING_CONFIRMATION`) has no existing hook to reuse. **Decision needed from product** (see §4).

## 3. Agreed fixtures (input for PBW-118 / T-27, T-28)

| Name                   | History                                            | Expectation under removal                                                                                                         |
| ---------------------- | -------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------- |
| `fifteenAll`           | A, B                                               | A− → 0-15; B− → 15-0; other event kept in order                                                                                   |
| `crossGame`            | team-1 wins game 1 (4 pts), team-2 +1              | A− reopens game 1 at 40-15 equivalent (3-1 points); no event dropped                                                              |
| `crossSet`             | team-1 wins set 1 (6-0), team-2 +1, best-of-3      | A− reopens set 1; pending set 2 disappears; `actionCount == actions.length`                                                       |
| `tiebreak`             | 6-6 then 3-3 in tie-break                          | B− keeps tie-break active, 3-2, all other points counted                                                                          |
| `noEligible`           | only team-2 points                                 | A− is a no-op, nothing persisted                                                                                                  |
| `finishedArchived`     | best-of-1 won 6-0, `finishedAt` set, archive saved | **Must be rejected** by the new correction path. Today team undo reopens it, clears `finishedAt`, leaves the archive entry stale. |
| `manualFinish`         | in-progress score, manually finished               | **Must be rejected.** Today team undo silently drops `finishedAt`.                                                                |
| `afterContinue`        | win → Continue → undo                              | Replays under uncapped setup; setup change is not reverted. Needs explicit rule.                                                  |
| `persistFail`          | write rejects                                      | Score, history and revision unchanged; retry works                                                                                |
| `trailingInadmissible` | win + extra points (corrupt record)                | Must be rejected as invalid history (today: silent drop)                                                                          |

Boundary tests are named `boundary:` in the test file; PBW-118 flips the ones marked as "must be rejected".

## 4. Open decisions for product / reviewer (HITL)

1. **Finished and archived matches:** confirm they are never reopened remotely. Today manual team undo can reopen them and leaves a stale archive entry; propose the engine-level guard (reject) in PBW-118, and fix the manual path as separate scope only if approved.
2. **No confirmation exists:** confirm that ordinary corrections need no confirmation and that PBW-118 should return a rejection, not `AWAITING_CONFIRMATION`, for invalid replay.
3. **No event ids / revision:** remote commands need a monotonic revision (not `actionCount`). Event ids are not required for removal-by-team; confirm no per-event identity is wanted (no migration).
4. **After Continue:** accept replay under the uncapped setup, or reject correction once a match was continued.
5. **Interrupted persistence:** acceptable behavior is reject-and-unchanged (already true in-session). Archive write remains best-effort.

## 5. Device and hardware status

| Check                                                                                 | Status  |
| ------------------------------------------------------------------------------------- | ------- |
| Replay, Continue, finalization/archive, cold-start characterization (jsdom/node unit) | PASS    |
| Prepared offline cold launch, installed PWA, Wi-Fi/data off, on iPad (T-06)           | NOT RUN |
| Safari vs installed-PWA storage eviction/persistence on iPadOS 17.7                   | NOT RUN |
| Native Capacitor offline cold start                                                   | NOT RUN |
