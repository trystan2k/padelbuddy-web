---
title: PBW-121 Set watch language, display and power safely
type: development-log
permalink: docs/development-logs/task-pbw-121-set-watch-language-display-and-power-safely
---

# Development Log: PBW-121

## Metadata

- Task ID: PBW-121
- Date (UTC): 2026-12-16
- Project: PadelBuddy Web (watch/)
- Branch: feature/PBW-121-watch-language-display-power
- Commits: 14ab84c, 29eed00, 08ff512, fb37c7b

## Objective

Slice 08 of Watch Phase 1: locked/disconnected settings (language, timers, brightness), display dim/sleep with safe wake, battery states and About, score-free, host simulator only.

## Implementation Summary

- Unit 1: settings model/sanitize (invalid data -> per-field defaults, bonds never touched, no write on load), settings store port, controller save/locale APIs, save-error toast, additive tokens.
- Unit 2: display power port, dim (60 s) / sleep (300 s) deadlines in `tick()` and pointer handling, wake touch eaten through release (second finger/drag-out), sleep disarms, battery low toast on crossing <=15%.
- Unit 3: list/option/language/About/off/dim-overlay screens, battery states, touch routing through controller, simulator keys (B battery, W save fault, Z reboot, J +60 s).
- Unit 4: 31 fixtures x 3 locales in screenshot manifest, reference overrides, regions-only comparator mode, docs.
- Review fix round: toast no longer hides Uncertain; tap dropped on dim/sleep; test hardening.

## Files Changed

- watch/src/core, application, ports, ui (settings, remote_controller, display_power, presenter, screens, ui_host, icons)
- watch/targets/simulator (adapters, sim world/app, scenario runner)
- watch/tests (settings, power, view, simulator manifest/comparator), watch/docs/design/design-tokens.json, README, simulator-setup
- docs/plan/Plan PBW-121 ..., docs/plan/PBW-121-findings.md

## Key Decisions

- `dimmed` compared with `remoteDimmed.png`; `settings` with `settingsRemote.png`; `settingsAuto` deferred to PBW-132.
- `lowbat`: status bar + strip regions; `nobattery`: status bar only (strip shows sync content, 34-39% vs 15% ceiling); thresholds unchanged.
- Low battery: brief toast on crossing, icon persists. Connection/Control mode rows inert.
- Dim scrim reuses existing `color.dimScrim.opa`; `display.dimScrimOpacity` token unused.

## Validation Performed

- `ctest --preset host-debug` 115/115 (95 screenshot tests); format/lint/typecheck green via `mise exec`.
- Independent code review: 1 major, 1 minor, 2 nits, all fixed.
- `pnpm complete-check`: see PR.
- Hardware: NOT RUN.

## Risks and Follow-ups

- Strip comparison for `nobattery` and `settingsAuto` owed to sync slices (PBW-132 etc.).
- Unused `display.dimScrimOpacity` token may be removed later.
- Linux CI `watch_host` not run locally.
