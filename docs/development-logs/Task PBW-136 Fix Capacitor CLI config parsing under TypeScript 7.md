---
title: PBW-136 Fix Capacitor CLI config parsing under TypeScript 7
type: development-log
permalink: docs/development-logs/task-pbw-136-fix-capacitor-cli-config-parsing-under-typescript-7
---

# Development Log: PBW-136

## Metadata

- Task ID: PBW-136
- Date (UTC): 2026-12-17
- Project: padelbuddy-web
- Branch: feature/PBW-136-capacitor-cli-typescript-7
- Commits: `chore(deps): bump capacitor cli to 8.7.1 for typescript 7 config loading`

## Objective

- Make Capacitor CLI commands load `capacitor.config.ts` again under TypeScript 7.

## Implementation Summary

- Root cause: `typescript ~7.0.2` (Dependabot bump `0a33118`) no longer exposes the classic compiler API. `requireTS()` in `@capacitor/cli` 8.4.2 calls `ts.transpileModule` and `ts.ModuleKind`, so every `cap` command failed with `Cannot read properties of undefined (reading 'CommonJS')`. Reproduced on Node 24.14.1 and Node 26.x: independent of the Node version.
- Fix: `@capacitor/cli` `~8.7.1` (dev dependency). It contains ionic-team/capacitor#8534, released in 8.5.0, which falls back to Node's native type stripping. `@capacitor/core`, `android` and `ios` stay on 8.4.x; only majors must match.
- Lockfile: only the `@capacitor/cli` subtree moves (`tar` 7 → 8, `xcode` 4.0.0 and its `simple-plist` chain added, unused `tar` 7 dependencies removed).

## Files Changed

- `package.json`, `pnpm-lock.yaml` (`@capacitor/cli` `~8.7.1`)
- `docs/plan/Plan PBW-136 ...md`, `docs/plan/PBW-136-findings.md`, this log

## Key Decisions

- Newest 8.x instead of the first fixed release (8.5.0): Dependabot raises `~` ranges to newer minors anyway, so the destination is verified now.
- Only the CLI moves: the runtime packages need a native sync and device validation, which is a separate decision.
- `pnpm mobile:sync` rewrites five tracked generated native files (app version 2.18.0 → 2.28.0, Capacitor paths 8.3.1 → 8.4.3, tabs in `capacitor.plugins.json`). They were reverted here: they belong to the next mobile sync, not to this fix.

## Validation Performed

- Node 24.14.1 (PR base): `pnpm exec cap --version` prints 8.7.1; `cap ls`, `cap doctor` and `pnpm mobile:sync` exit 0, and the sync log ends with "Sync finished". `cap --version` also passes on Node 26.15.0.
- `pnpm complete-check` green on Node 24.14.1: 106 files and 1245 tests pass; E2E 129 passed and 1 pre-existing skip.
- CI: see PR.

## Risks and Follow-ups

- Capacitor 8.7.0 ships a Critical native bridge security fix (GHSA-7h4g-wwcm-g79w). Installed `@capacitor/ios` and `@capacitor/android` 8.4.3 are inside the affected range (< 8.7.0). Upgrading them needs `cap sync`, a native rebuild and device validation: separate decision.
- The committed native projects were last synced at app 2.18.0 and Capacitor 8.3.1; the next `mobile:sync` rewrites them.
