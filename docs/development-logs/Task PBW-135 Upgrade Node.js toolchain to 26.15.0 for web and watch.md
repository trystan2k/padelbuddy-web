---
title: PBW-135 Upgrade Node.js toolchain to 26.15.0 for web and watch
type: development-log
permalink: docs/development-logs/task-pbw-135-upgrade-nodejs-toolchain-to-26150-for-web-and-watch
---

# Development Log: PBW-135

## Metadata

- Task ID: PBW-135
- Date (UTC): 2026-12-17
- Project: padelbuddy-web
- Branch: feature/PBW-135-node-26-toolchain
- Commits: `chore: upgrade node to 26.15.0 across web and watch toolchain`

## Objective

- Move every Node pin from 24.14.1 to 26.15.0 (Node 26 "Lithium", Active LTS) across the web app, CI and the watch toolchain, in one change.

## Implementation Summary

- Assessment first (2026-12-16, scratch copy on Node 26.11.1, no repo change): all 84 dependency engine ranges accept 26.x, native dependencies are N-API only, no deprecated Node API in first-party code, `pnpm complete-check` and the watch simulator build green, generated fonts byte-identical.
- Web: `package.json` engines `^26.15.0`; `NODE_VERSION: 26.15.0` in `ci.yml`, `release.yml` and `preview-release-pr.yml`; README; Copilot instructions, which now point at `package.json` because `mise.toml` is not committed.
- Watch exact pins moved in lockstep with CI `NODE_VERSION`: `tools/fonts/fonts.lock.json`, `tools/fonts/package.json` and `package-lock.json`, `HOST_NODE` in `tools/firmware/build.sh` and `tools/toolchain-smoke/run.sh`, the assertion in `tests/bootstrap/test_pins.py`, and the three watch docs. `toolchain-handoff.md` gets a dated re-verification row instead of a silent pin edit.
- Machine, not in the repo: `mise install node@26.15.0` and the local `mise.toml`. ESP-IDF v5.5.5, `~/.espressif`, the LVGL checkouts, esp-emu and Bumble have no Node dependency and were left alone.

## Files Changed

- `package.json`, `.github/workflows/{ci,release,preview-release-pr}.yml`, `README.md`, `.github/copilot-instructions.md` (web pins)
- `watch/tools/fonts/{fonts.lock.json,package.json,package-lock.json}`, `watch/tools/firmware/build.sh`, `watch/tools/toolchain-smoke/run.sh`, `watch/tests/bootstrap/test_pins.py` (watch pins)
- `watch/README.md`, `watch/docs/toolchain-handoff.md`, `watch/docs/simulator-setup.md` (docs)
- `docs/plan/Plan PBW-135 ...md`, `docs/plan/PBW-135-findings.md`, this log

## Key Decisions

- One atomic change across web, watch and CI: the watch pins are exact-match, and `build.sh` and `run.sh` fail BLOCKED on a partial bump.
- `package-lock.json` was hand-edited on its single root `engines` line; the `npm ci` from the simulator build tree accepted it on Node 26.15.0.
- `docs/plan/Plan PBW-120` and `PBW-122` keep their Node 24.14.1 mentions: they record what was done then.
- `run.sh` was not re-run in full: steps 1–3 (vendor demo, HID example, LVGL port) do not invoke Node.

## Validation Performed

- Node 26.15.0: `pnpm complete-check` green. 106 files and 1245 tests pass with 89.59% line coverage (floor 80%); E2E 129 passed and 1 pre-existing skip; build and prerender pass.
- Watch simulator on Node 26.15.0: configure, build and `ctest` 130/130 pass. The nine `pb_font_*.c` sha256 equal the Node 24.14.1 baseline, and the smoke font hash `8a4b2073…c25b0d` is unchanged.
- Firmware on Node 26.15.0: `tools/firmware/build.sh` from a clean temporary directory, `ok node 26.15.0`, app image 1348976 bytes, `dependencies.lock` unchanged.
- No `DeprecationWarning` or `ExperimentalWarning` in any log.
- CI: see PR.

## Risks and Follow-ups

- Global npm packages are per Node install: `@google/gemini-cli` under the mise `node/24.14.1` prefix leaves `PATH` inside the repo. Reinstall it under 26.15.0 or move it to `node-globals`.
- `test/components/ui/TopBar/AppHelpSpotlight.browser.test.tsx` asserts synchronously right after `dispatchEvent`. It failed once under CPU load and passed on retry; a `waitFor` would make it robust.
- Physical watch validation remains NOT RUN (unchanged).
