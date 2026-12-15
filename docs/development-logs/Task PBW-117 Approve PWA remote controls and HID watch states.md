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

- Added 21 Pencil frames (7 states × es/en/pt) to `docs/design/padelbuddyweb.pen`, copied from `Game Screen` and `Game Screen – Side Change Modal`. Only additions: a status chip in the top bar and a popover.
- States: Off, Panel Off (setup steps), Panel On (A/Q/B/W key map), On indicator, Turned off by dialog, Turned off on focus loss, Unavailable (no eligible match).
- Wrote `watch/docs/design/pwa-remote-handoff.md`: decisions, frame list, guard matrix, accessibility/non-color table, three-locale copy deltas, watch fixture review, open points.
- Reviewed watch HID fixtures (score-free, stacked layout retained) and checked catalog parity (149 keys, placeholders match) by script.
- Plan: `docs/plan/Plan PBW-117 Approve PWA remote controls and HID watch states.md`.

## Files Changed

- Design: `docs/design/padelbuddyweb.pen`
- Docs: `watch/docs/design/pwa-remote-handoff.md`, `docs/plan/Plan PBW-117 …md`, this log

## Key Decisions

- Name "Watch remote" instead of PRD "Remote control": Setup already has the default legacy "Remote Controller"; distinct name avoids confusion (needs product confirmation).
- Chip in top bar opens a popover; touch scoring never disabled; always starts Off.
- No native/GATT copy in PWA frames (slice 13).

## Validation Performed

- Layout checked with bounds/problems on all new frames (only pre-existing clipping inherited from source frames) and screenshots of the main states in all three locales.
- Watch catalogs: key parity and placeholder parity script. Watch PNG samples reviewed in es/en/pt.
- `pnpm complete-check`: see PR.

## Risks and Follow-ups

- Product approval of the frames and the naming decision is pending (HITL).
- Text-field/IME/modifier/repeat are silent filters (no frame needed).
- VoiceOver behavior is specified, not verified on device (slice 06/11).
- Hardware results: NOT RUN.
