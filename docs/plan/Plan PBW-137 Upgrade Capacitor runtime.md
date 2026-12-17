# Plan PBW-137: Upgrade Capacitor runtime packages (native bridge security fix)

## Scope change

Issue text targets `~8.7.1`. `main` already had `core`, `cli`, `ios` on `~9.2.0`; only `@capacitor/android` stayed `~8.4.3` (vulnerable range). Decision (user): align Android to `~9.2.0`; 9.2 is past the 8.7.0 fix.

## Acceptance criteria -> evidence

| AC                                                                   | Implementation                                                                                                  | Evidence                                                                                                                                                                     |
| -------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| All `@capacitor/*` aligned, doctor clean                             | `package.json` android `~9.2.0`                                                                                 | `pnpm exec cap doctor` shows 9.2.0 for cli/core/android/ios                                                                                                                  |
| `pnpm mobile:sync` completes, generated changes committed            | sync + `cap migrate` output                                                                                     | sync ran clean; native diff committed                                                                                                                                        |
| iOS builds on UIScene/SwiftUI entry; URL/user-activity still handled | `App.swift` `.onOpenURL` / `.onContinueUserActivity` forward to `SceneDelegateProxy`; `Main.storyboard` removed | `xcodebuild` Debug simulator build succeeded; app has no custom URL schemes/universal links, `AppDelegate` had stock handlers only                                           |
| Native builds succeed                                                | Gradle 9.8.2 / AGP 9.4.1 / SDK 37; deployment target iOS 16                                                     | `./gradlew assembleDebug` and `assembleRelease` (R8) succeeded; `xcodebuild` Release simulator build succeeded; signed `mobile:build:*` need keystore/Apple signing (manual) |
| Device validation                                                    | n/a (manual)                                                                                                    | Listed in PR for the user                                                                                                                                                    |
| `pnpm complete-check`                                                | -                                                                                                               | final gate                                                                                                                                                                   |
| Dependabot alert resolved                                            | after merge                                                                                                     | post-merge                                                                                                                                                                   |

## Notes

- `cap migrate` ran with PNPM selected; its unrelated dependency bumps and `^` ranges were reverted.
- Android `minSdk` 24 -> 26 (Capacitor 9 minimum). iOS target 15 -> 16.
- Android edge-to-edge enabled; app CSS derives its own `--safe-area-inset-*` from `env()`, so the SystemBars `native` default needs no config.
- `Package.resolved` untracked (now gitignored per guide).
