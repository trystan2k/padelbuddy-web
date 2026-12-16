# Plan PBW-119 — Score with the watch in a prepared offline PWA

Branch: `feature/PBW-119-score-with-watch-offline-pwa` (base origin/main, after PBW-134 / PR #199).

## Acceptance criteria → evidence

| AC                                                                                                                        | Evidence                                                                                                                                                                                                                                                                                                                                           |
| ------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| A/Q/B/W (or configured keys) score once per valid press; repeat, edits, IME, shortcuts, dialog/focus guards block scoring | Delivered and tested in PBW-134 (`useInputHandler` Vitest, `e2e/remote-controller.happy-path.spec.ts`). Re-verified by the full suite.                                                                                                                                                                                                             |
| Existing keyboard bindings, legacy aliases, media buttons and touch keep working                                          | PBW-134 Vitest legacy-alias/media tests; touch covered by existing E2E (`active-match.happy-path.spec.ts`).                                                                                                                                                                                                                                        |
| Prepared offline cold launch supports all four actions and restores committed state after reload                          | New `e2e/watch-offline.edge-case.spec.ts` (production build, real service worker, `context.setOffline`): waits until the whole precache manifest is cached, applies "Use watch keys", starts a match, closes the page, goes offline, cold-opens the match URL, scores A/B/A/Q/B/W, reloads offline and asserts committed 15-15, then scores again. |

## Decisions

- No app code change: the existing SW precache plus IndexedDB persistence already satisfy the AC; the gap was test coverage.
- Spec runs on Chromium only: Playwright WebKit fails with internal navigation errors when combining service workers and `setOffline`.
- Real-watch run stays NOT RUN (hardware, slice 11).
