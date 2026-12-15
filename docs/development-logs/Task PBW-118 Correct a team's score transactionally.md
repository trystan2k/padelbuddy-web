---
title: PBW-118 Correct a team's score transactionally
type: development-log
permalink: docs/development-logs/task-pbw-118-correct-a-teams-score-transactionally
---

# Development Log: PBW-118

## Metadata

- Task ID: PBW-118
- Date (UTC): 2026-12-15
- Project: PadelBuddyWeb
- Branch: feature/PBW-118-correct-team-score-transactionally
- Commit: f4d7682 (tests), 595499a (review fixes)

## Objective

- Watch Phase 1 slice 05: prove that team-specific score correction (A−/B−) is transactional, using the existing React scoring authority.

## Implementation Summary

- `session.undoScoreActionForTeam` already implements the behavior; no production change was needed.
- Added `test/current-match/team-correction.test.ts` (contract tests with an in-memory persistence fake storing encoded records, reload via `hydrateCurrentMatchStartup`).
- Covers: 15–15 A−/B−; cross-game, cross-set, tie-break for both teams with independent projected-score expectations; no eligible point; failed write and retry; finished/manually-finished/post-Continue parity with manual undo incl. untouched seeded archive; 24 rapid mixed manual + correction calls serialized and equal after reload.

## Files Changed

- test/current-match/team-correction.test.ts (new)
- docs/plan/Plan PBW-118 Correct a team's score transactionally.md
- docs/development-logs/Task PBW-118 Correct a team's score transactionally.md

## Key Decisions

- Approved plan row 05 and PBW-114 discovery §4 govern over the stale Linear AC 3: watch correction equals manual team undo; finished/archived/post-Continue are not newly rejected; no invalid-history guard; no confirmation. Linear AC wording updated to match.
- No E2E: no browser-observable change (HID wiring is slice 06).

## Validation Performed

- typecheck, lint, oxfmt, `vitest test/current-match` (122 tests) green.
- Independent code review: 1 major + 1 minor (replay score oracle, archive seeding), both fixed in 595499a.
- `pnpm complete-check`: see PR.

## Risks and Follow-ups

- Archive entries stay stale after reopening a finished match (accepted boundary).
- Monotonic revision for remote commands is Phase 2.
