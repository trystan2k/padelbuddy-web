# Plan PBW-136 — Fix Capacitor CLI config parsing under TypeScript 7

No production `src/` change. `@capacitor/cli` is the only moving package: a dev dependency used at `cap sync`, `copy` and `build` time. `@capacitor/core`, `android` and `ios` stay on 8.4.x; Capacitor requires matching majors only.

| Acceptance criterion                    | Implementation                                                                                                                                                                                                       | Evidence                                                    |
| --------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------- |
| `cap` loads `capacitor.config.ts` again | Bump `@capacitor/cli` to `~8.7.1`, the newest 8.x. It contains upstream fix ionic-team/capacitor#8534 (released in 8.5.0): without the classic compiler API it loads the config through Node's native type stripping | `pnpm exec cap --version`, `cap ls` and `cap doctor` exit 0 |
| `pnpm mobile:sync` completes            | No script change                                                                                                                                                                                                     | Sync log ends with "Sync finished"                          |
| QA gate stays green                     | No application code change                                                                                                                                                                                           | `pnpm complete-check`; PR CI                                |

Root cause: `typescript ~7.0.2` no longer exposes `transpileModule` or `ModuleKind`, and `requireTS()` in CLI 8.4.2 calls both. Reproduced on Node 24.14.1 and Node 26.x, so it is independent of the Node version. 8.4.3 was released after the fix but does not contain it.

Edge case: `cap doctor` reports a missing `mobile/android/app/src/main/assets/public` on a clean checkout; `cap copy` creates it.

Out of scope: Capacitor 8.7.0 ships a native bridge security fix (GHSA-7h4g-wwcm-g79w, Critical) for `@capacitor/ios` and `@capacitor/android` from 8.4.0 up to 8.7.0. Upgrading the runtime packages needs a native sync and device validation, so it is a separate decision.
