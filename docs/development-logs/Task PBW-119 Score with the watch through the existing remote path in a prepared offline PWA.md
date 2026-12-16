# Task PBW-119 — Score with the watch in a prepared offline PWA

- **ID:** PBW-119 · **Date:** 2026-12-15 · **Project:** PadelBuddy Web
- **Branch:** `feature/PBW-119-score-with-watch-offline-pwa`
- **Commits:** test: cover watch keys scoring in a prepared offline PWA; fix: address review findings; docs commit with plan/log/findings

## Objective

Verify scoring with the watch (A/Q/B/W via the existing Remote Controller path) end to end. PBW-134 covered the key guards and legacy behavior. The open criterion was the offline cold launch.

## Implementation summary

No app code changed. New Playwright spec runs against the production build with the real service worker. It waits for the full precache manifest to be cached, applies "Use watch keys", starts a match, closes the page, goes offline, cold-opens the match, scores all four actions, reloads offline and checks the committed 15-15 state, then scores again.

## Files changed

- `e2e/watch-offline.edge-case.spec.ts`
- `e2e/helpers/persistence.ts`
- `docs/plan/Plan PBW-119 …md`, `docs/plan/PBW-119-findings.md`, this log

## Key decisions

- Chromium only. Playwright WebKit fails with internal navigation errors when combining service workers and `setOffline`.
- Readiness waits for the whole precache manifest, not a cache-size guess.
- Test does not use `resetPersistence`: its reset races with service-worker install and wiped the cache (about 50% flaky). The fixture already clears state.
- Test uses its own pages so fixture teardown and screenshots keep working.

- `complete-check` first failed on an existing webkit flake (`persistence-recovery` schema-mismatch test). Cause: the seed helper loaded the app, and its late startup pass consumed the seeded record before the test navigated. Fixed in `e2e/helpers/persistence.ts` by seeding from `/manifest.json` (no app). No app code change.

## Validation performed

typecheck, lint and format green. Spec passed 6/6 consecutive runs on Chromium. Independent review: 1 minor finding, fixed. `pnpm complete-check` passed on the final code state (1245 Vitest, 129 e2e passed, 1 skipped by design).

## Risks and follow-ups

- Real-watch run (Bluetooth keyboard, non-QWERTY layout) is NOT RUN; waits for hardware (slice 11).
- Offline cold launch is verified on Chromium only; WebKit and iPadOS Safari need the manual hardware check.
