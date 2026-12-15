# Plan PBW-116 — Pin host and Waveshare toolchains

AFK slice 03/20, no dependencies. No production `src/` change; no watch scoring engine.

| Acceptance criterion                                                                                                 | Implementation                                                                                                 | Evidence                                                                    |
| -------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------- |
| Compile vendor LVGL demo and isolated HID example for ESP32-S3; verify SDL2 host build and shared LVGL/font pipeline | `watch/tools/toolchain-smoke/run.sh` (clean clone of pinned SHAs, builds all four checks)                      | Clean run: ALL PASS (recorded in `watch/docs/toolchain-handoff.md` Results) |
| Pin SDK, BSP, compiler, host dependencies and generation inputs                                                      | Pin table in handoff; `vendor-lvgl-demo.dependencies.lock` (registry hashes); commit SHAs asserted by `run.sh` | `run.sh` fails on commit or lock drift                                      |
| Record versions and results in toolchain handoff; no physical validation claimed                                     | `watch/docs/toolchain-handoff.md`; pointer in `simulator-setup.md`                                             | Hardware rows marked NOT RUN                                                |

Edge cases: missing SDL2 metadata, mismatched LVGL pins (found: host 9.6.0-dev vs vendor 9.5.0, fixed by `release/v9.5`), unavailable vendor component. Traceability: SIM-01/05, WATCH-01, I18N-04, NFR-07; WP-00/05/12; T-15/17/21.
