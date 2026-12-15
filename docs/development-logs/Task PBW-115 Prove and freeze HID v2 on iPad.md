---
title: PBW-115 Prove and freeze HID v2 on iPad
type: development-log
permalink: docs/development-logs/task-pbw-115-prove-and-freeze-hid-v2-on-ipad
---

# Development Log: PBW-115

## Metadata

- Task ID: PBW-115
- Date (UTC): 2026-12-15T00:00:00Z
- Project: padelbuddy-web
- Branch: feature/PBW-115-prove-freeze-hid-v2-ipad
- Commit: 1afc1b0, 5d539b1, e77bee9

## Objective

- Freeze the HID v2 four-action keyboard contract (A+/A−/B+/B−) as shared TS/C++ fixtures and provide the means to prove it on a real iPad (Safari and installed PWA).

## Implementation Summary

- Contract JSON with four actions, 8-byte down reports, neutral release, rules (no modifiers/repeat/IME, no global Undo, no ACK).
- C++ header mirroring the JSON; TS test parses the header to keep both in sync, plus a reference mapper by `event.code`.
- Standalone capture page and protocol doc for real-device runs.
- iPad Simulator (iPad Pro 11-inch M5, iOS 26.4.1): page loaded in Safari; key injection BLOCKED (no Accessibility permission for osascript).

## Files Changed

- watch/contracts/hid-v2.json, watch/contracts/hid_v2_fixtures.h (contract)
- test/watch/hid-v2-contract.test.ts (25 tests)
- watch/tools/hid-capture/index.html, manifest.webmanifest (capture harness)
- watch/docs/discovery/PBW-115-hid-v2-ipad-capture.md, evidence/PBW-115-simulator-capture-page-loaded.jpg (protocol, results)
- docs/plan/Plan PBW-115 Prove and freeze HID v2 on iPad.md

## Key Decisions

- Single JSON source of truth; header synced by test (no firmware tree yet).
- Map by `event.code`; `event.key` fallback only with real-layout evidence and contract update.
- Simulator evidence labelled SIMULATOR; never presented as real Bluetooth HID.

## Validation Performed

- New test 25/25; tsc, oxlint, oxfmt clean on touched files.
- Independent code review: one required finding (real-iPad proof outstanding), no code defects.

## Risks and Follow-ups

- AC1 unmet until user runs protocol on real iPad (Safari + PWA, Auto-Lock); rows NOT RUN. PR held.
- Contract stays "frozen pending real captures"; revise if layout conflicts appear.
