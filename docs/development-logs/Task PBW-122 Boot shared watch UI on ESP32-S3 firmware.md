---
title: PBW-122 Boot shared watch UI on ESP32-S3 firmware
type: development-log
permalink: docs/development-logs/task-pbw-122-boot-shared-watch-ui-on-esp32-s3-firmware
---

# Development Log: PBW-122

## Metadata

- Task ID: PBW-122
- Date (UTC): 2026-12-16
- Project: PadelBuddy Web
- Branch: feature/PBW-122-boot-watch-ui-esp32
- Commits: 0123414, 0b8c65a, 3ba6ee9, 32d2fe9 (+ docs commit)

## Objective

Boot the shared LVGL watch UI on the ESP32-S3 (Waveshare 2.06) firmware, fault-safe and disarmed, with NVS persisting only validated preferences, and publish versioned firmware artifacts with flash/recovery steps through CI. Physical evidence is left to lab (slice 11).

## Implementation Summary

- Shared build module (`cmake/shared-ui.cmake`, `version.cmake`) used by simulator and firmware.
- Host-testable firmware adapters: settings codec (CRC), NVS settings store, panel power, read-only battery monitor, touch router, placeholder HID transport, RAM bond store, boot sequence; `firmware` CTest label.
- ESP-IDF v5.5.5 project (`targets/firmware`), `padelcfg` NVS partition, pinned components and `dependencies.lock`, `tools/firmware/build.sh`.
- CI `watch_firmware` job, `package.py` (versioned artifact, SHA256SUMS, build-info.json), `docs/firmware-flash.md`.
- Review fix round: E-LCD02 latches via `RemoteController::hardwareFault`, PR head SHA recorded, E-NV01 doc case.

## Files Changed

- `watch/cmake/*`, `watch/CMakeLists.txt`, `watch/targets/simulator/CMakeLists.txt` (shared build)
- `watch/targets/firmware/**` (project, adapters, glue, lock)
- `watch/tools/firmware/{build.sh,package.py}`, `.github/workflows/ci.yml`
- `watch/src/application/remote_controller.*`, `watch/src/ui/screens/screens.cpp` (int cast for Xtensa)
- `watch/tests/**` (firmware tests, config/pin/package tests)
- `watch/docs/*`, `watch/README.md`, `docs/plan/*`

## Key Decisions

- Boot to pair screen; pairing fails at once with E-HID00 (settings not reachable on device until slice 10).
- Settings in dedicated `padelcfg` NVS partition; corrupt data -> defaults, only that partition erased, bonds untouched.
- Battery strictly read-only. Panel fault latches and disarms; no light/deep sleep.
- Node/Python pins kept in sync with the host toolchain; IDF cloned at pinned commit in CI instead of Docker.

## Validation Performed

- `ctest --preset host-debug`: 123/123 after fixes.
- Clean local ESP-IDF v5.5.5 build with `-Werror`: app 848064 B, ~80% of factory partition free.
- actionlint, shellcheck, oxfmt clean. Independent code review: 0 critical/major, 3 minor fixed, 3 nits observed.
- `pnpm complete-check`: see PR.
- Hardware (boot, display, touch, PMIC, wake, vendor-image first boot): NOT RUN.

## Risks and Follow-ups

- `watch_firmware` CI job unproven until first PR run (cache, artifact upload).
- BSP `bsp_display_new` aborts on SPI/panel failure; E-LCD01 covers only returned errors.
- Touch effectively single-touch; AXP2101 battery reads may need gauge enable (reported unavailable).
- Lab: console output, first frame, wake with panel off (slice 11).
