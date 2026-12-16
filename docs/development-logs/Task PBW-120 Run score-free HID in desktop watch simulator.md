# Task PBW-120 — Run score-free HID in desktop watch simulator

- **ID:** PBW-120 · **Date:** 2026-12-16 · **Project:** PadelBuddy Web
- **Branch:** `feature/PBW-120-score-free-hid-desktop-watch-simulator`
- **Commits:** plan; host build and asset generation; HID controller; LVGL screens; screenshot gate and CI job; review fixes; docs

## Objective

Deliver slice 07: a 410 × 502 SDL2/LVGL watch simulator for Phase 1 HID. Mock pairing and PWA verification lead to a locked remote; a 900 ms hold arms it and four distinct intentions are sent. It never shows a score, invents an ACK or replays.

## Implementation summary

- Host CMake build (`watch/`), LVGL v9.5.0 and SDL2 pinned by commit, token, catalog and font generators with negative tests.
- Score-free controller with fake clock, transport and bond store: pairing, PWA verification, hold gesture, single in-flight send, uncertainty and recovery, no queue or replay.
- LVGL presenter and screens, SDL mouse/touch input, CLI (`--locale`, `--fixture`, `--capture`), stdout intent log, keyboard mock controls.
- 51 named screenshot CTests (17 fixtures × 3 locales) with a symmetric tolerance comparator and negative tests. New `watch_host` CI job wired into the aggregate `ci` job.

## Files changed

`watch/CMakeLists.txt`, `CMakePresets.json`, `cmake/`, `src/`, `targets/simulator/`, `tests/`, `tools/{i18n,fonts}/`, `README.md`, `docs/simulator-setup.md`, `docs/design/design-tokens.json` (font.chip), `.github/workflows/ci.yml`, `.gitignore`, `.oxlintrc.json`, `.oxfmtrc.json`, plan, findings, this log.

## Key decisions

- User decision: the `lock` fixture is compared against `remoteLocked.png` (existing `lock.png` shows a score).
- Dim and Settings are inert in this slice (PBW-121). `remoteDimmed` and sync fixtures are out of scope.
- Fetched SDL2 by default; system SDL2 is opt-in.
- Icons are drawn as vectors, close to the design but not pixel-exact. Thresholds were never loosened.

## Validation performed

`ctest --preset host-debug` 68/68 on macOS after review fixes; format, lint and typecheck green. Independent review: 3 required findings, all fixed with failing-first tests (see findings ledger).

## Risks and follow-ups

- The `watch_host` CI job has not run on Linux; the SDL2 build and the pixel match under the dummy driver are unverified until CI runs.
- Physical watch and iPad: NOT RUN.
- `actions/setup-python@v6` tag assumed valid.
