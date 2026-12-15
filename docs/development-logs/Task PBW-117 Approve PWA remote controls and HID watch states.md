---
title: Task PBW-117 Approve PWA remote controls and HID watch states
type: note
permalink: padelbuddy-web/development-logs/task-pbw-117-approve-pwa-remote-controls-and-hid-watch-states
---

# Development Log: PBW-117

## Metadata

- Task ID: PBW-117
- Date (UTC): 2026-12-15
- Project: padelbuddy-web
- Branch: feature/PBW-117-approve-pwa-remote-controls-and-hid-watch-states
- Commit: see PR

## Objective

- HITL design slice 04/20: design the PWA watch-remote opt-in, visible status, guarded states and offline handoff against the existing scoring frames, and review the HID watch states. No production code.

## Implementation Summary

- First draft added 21 Pencil frames (fixed A/Q/B/W opt-in popover). Review showed the app already has a configurable Remote Controller modal; product chose to use it (source of truth = current app). The 21 frames were deleted.
- Added 4 Pencil frames documenting the current modal (en/es/pt + Listening) at y = 6720.
- Rewrote `watch/docs/design/pwa-remote-handoff.md`: current-app analysis, reuse for the watch, gaps, watch HID fixture review, open points.
- Created PBW-134 for the minimal code adaptation (code-based bindings, repeat/IME/dialog guards, immediate keyboard add, regression tests).

## Files Changed

- Design: `docs/design/padelbuddyweb.pen`
- Docs: `watch/docs/design/pwa-remote-handoff.md`, plan, this log

## Key Decisions

- Option B: no per-match opt-in; keys configurable through the existing modal; minimal, backward-compatible code changes in PBW-134.
- PBW-119 and PRD REACT-03 assume opt-in/off-by-default; to be reconciled.

## Validation Performed

- Pencil frames checked with screenshots; code behavior verified by reading `src/components/SetupScreen/RemoteConfigurationModal.tsx` and `src/lib/input/*`.
- Watch catalogs: key parity and placeholder parity script. Watch PNG samples reviewed in es/en/pt.
- `pnpm complete-check`: see PR.

## Risks and Follow-ups

- AC reinterpretation (no opt-in/status/guard frames) needs user confirmation.
- PBW-134 (code), reconcile PBW-119 and PRD wording.
- Hardware results: NOT RUN.
