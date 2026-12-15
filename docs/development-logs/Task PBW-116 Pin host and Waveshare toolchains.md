# Task PBW-116 — Pin host and Waveshare toolchains

- **ID:** PBW-116 · **Date:** 2026-12-15 · **Project:** PadelBuddy Web · **Branch:** `feature/PBW-116-pin-watch-toolchains`
- **Commits:** `docs: pin host and Waveshare toolchains with clean smoke script`, `fix: address review findings`

## Objective

Pin and prove the host (SDL2/LVGL) and Waveshare ESP32-S3 toolchains; record versions in a handoff; no physical validation.

## Implementation summary

- Built vendor LVGL demo (ESP-IDF v5.5.5, LVGL 9.5.0, BSP 2.0.1) and stock `esp_hid_device` for ESP32-S3.
- Found host/firmware LVGL mismatch (9.6.0-dev vs 9.5.0); moved host to `lv_port_pc_vscode` `release/v9.5` with `v9.5.0` submodule.
- Verified `lv_font_conv` 1.5.3 output is reproducible and compiles for host and xtensa.
- `watch/tools/toolchain-smoke/run.sh` runs all checks from clean and enforces pins.

## Files changed

`watch/docs/toolchain-handoff.md` (new), `watch/docs/simulator-setup.md` (pointer), `watch/tools/toolchain-smoke/{run.sh,vendor-lvgl-demo.dependencies.lock}` (new), plan and this log.

## Key decisions

- Host versions are enforced, not installed (Homebrew can't pin old versions).
- Review findings fixed: host pin enforcement, full font hash baseline, checkout of pinned port commit instead of branch tip.
- HID example is the stock IDF example, not board-specific.

## Validation

Two clean `run.sh` runs: ALL PASS (second after review fixes). oxfmt clean. Hardware: NOT RUN.

## Risks / follow-ups

Host pins fail on newer Homebrew until bumped. Product `lv_conf.h`, fonts, firmware tree: later slices (PBW-120/122).
