# Task PBW-137 Upgrade Capacitor runtime

- **ID:** PBW-137 · **Date:** 2026-12-17 · **Project:** PadelBuddy Web · **Branch:** feature/PBW-137-upgrade-capacitor-runtime

## Objective

Remove the Capacitor native bridge vulnerability (GHSA-7h4g-wwcm-g79w) from both native apps.

## Implementation summary

Issue asked for ~8.7.1, but main already had core/cli/ios on ~9.2.0 and only android on ~8.4.3. User chose aligning android to ~9.2.0. Ran `cap migrate` (PNPM), reverted its unrelated dependency bumps and `^` ranges, re-ran `pnpm mobile:sync`.

## Files changed

- `package.json`, `pnpm-lock.yaml`: android ~9.2.0.
- Android: variables/build/settings gradle, wrapper 9.8.2, AGP 9.4.1, SDK 37, minSdk 26, edge-to-edge in `MainActivity`, Cordova wiring removed, generated sync files.
- iOS: `App.swift`, `CapacitorView.swift`, `SceneDelegate.swift`, reduced `AppDelegate.swift`, `Info.plist` scene manifest, `Main.storyboard`/`debug.xcconfig` removed, deployment target 16, `CapApp-SPM` symlink, stale `Package.resolved` files untracked/removed.
- Plan, findings ledger.

## Key decisions

- Capacitor 9 instead of 8.7.1 (user-approved).
- No `insetsHandling` override: app CSS derives safe-area vars from `env()`.

## Validation performed

`cap doctor` clean; `assembleDebug`/`assembleRelease`; `xcodebuild` Debug and Release simulator; independent code review (2 fixed, 2 observed); `pnpm complete-check` (see PR).

## Risks and follow-ups

- Manual: signed builds, device validation (launch, scoring, speech, share, settings, media buttons), cold/warm URL handling n/a (no schemes).
- Behavior: Android minSdk 24→26, iOS 15→16, edge-to-edge layout on Android needs visual check.
- Dependabot alert closes after merge.
- Observed, not fixed: `scripts/sync-ios-version.mjs` only syncs first build number; hardcoded build-tools 36.1.0.
