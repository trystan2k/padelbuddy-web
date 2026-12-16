# Padel Watch Remote — host simulator

A 410 × 502 SDL2 + LVGL desktop simulator of the watch for **Phase 1: score-free Bluetooth HID**. The watch never models a score or an acknowledgement. React stays the only scoring authority, and the simulator never contacts it or emits OS key events.

Hardware (the Waveshare watch and a real iPad) is **NOT RUN**. Everything here is host evidence.

## Build and run

Prerequisites are in [docs/simulator-setup.md](docs/simulator-setup.md): CMake ≥ 3.25, Ninja, a C/C++17 compiler, Python 3.13 and Node 24.14.1 (for `lv_font_conv`).

```sh
cd watch
cmake --preset host-debug          # first run needs network, see below
cmake --build --preset host-debug
build/host-debug/bin/padel-watch-sim --locale en
```

- **First configure** fetches pinned sources into `build/host-debug/_deps` (LVGL v9.5.0 at `85aa60d…`, SDL2 `release-2.32.10` at `5d24957…`), downloads the Barlow Semi Condensed TTFs (hash-checked against `tools/fonts/fonts.lock.json`), installs `lv_font_conv` 1.5.3 from `tools/fonts/package-lock.json`, and installs Pillow 13.0.0 from `tests/simulator/requirements.txt` (`--require-hashes`) into `build/host-debug/screenshot-venv`. Nothing is checked in from upstream.
- **Disconnected rebuild** after one successful configure: `cmake --preset host-debug -DFETCHCONTENT_FULLY_DISCONNECTED=ON`. Nothing is downloaded at run time or in warm test runs.
- **Installed SDL2 instead of the pinned source** (explicit opt-in, e.g. Homebrew `sdl2` = sdl2-compat): `cmake --preset host-debug-system-sdl2`. It never falls back to SDL3.
- `build/` is ignored by git and by the web lint and format tools.

## Command line

```
padel-watch-sim [--locale es-ES|en|pt-BR] [--fixture <id>] [--capture <png>]
                [--init-fail <code>] [--smoke] [--list-fixtures] [--help]
```

| Option            | What it does                                                                                    |
| ----------------- | ----------------------------------------------------------------------------------------------- |
| `--locale`        | UI language. Spanish (`es-ES`) is the default and the fallback.                                 |
| `--fixture <id>`  | Start at that screen state, reached by driving the real controller with fake time, then frozen. |
| `--capture <png>` | With `--fixture`: render one frame, write a native 410 × 502 PNG and exit.                      |
| `--init-fail <c>` | Normal boot, but startup fails with that safe diagnostic code.                                  |
| `--smoke`         | Render once, check the window and buffer are 410 × 502, print a summary and exit.               |
| `--list-fixtures` | Print the 17 fixture IDs.                                                                       |

`SDL_VIDEODRIVER=dummy` runs the same path with no display (used by CI). Default launch goes through mock startup and the no-bond flow.

Fixtures: `startup hwfail pair pairing paired pairfail pairtimeout verifyPwa lock remoteLocked remote remoteSent remoteBusy remoteNotSent remoteOff lost reconnect`. They use the names of `docs/design/screens/<es|en|pt>/<id>.png`. `lock` renders the locked remote layout and is compared with `remoteLocked.png` (owner decision; `lock.png` stays a synchronized design asset).

## Using the simulator

Mouse and touch both feed the same gesture path the product uses: a mouse click is pointer 0, each finger is its own pointer. Hold the unlock bar for 900 ms and release inside it to arm; then tap A+/A−/B+/B−. Intent, report stage and local outcome go to stdout, for example:

```
intent ADD_POINT_B
report ADD_POINT_B down 00 00 05 00 00 00 00 00
report ADD_POINT_B release 00 00 00 00 00 00 00 00
outcome sent (local link accepted both reports)
```

"Sent" means the local link accepted both reports. It never means the PWA scored. No credentials, peer address, score or acknowledgement are logged.

**Mock link controls** are simulator-only keys, not product widgets. They stand in for what a real HID link and the operator would do:

| Key | Mock event                          | Key | Mock event                        |
| --- | ----------------------------------- | --- | --------------------------------- |
| `P` | pairing succeeds                    | `L` | link down                         |
| `U` | pairing with an unsupported host    | `K` | link up (known host)              |
| `X` | pairing fails                       | `E` | link error                        |
| `N` | local link accepts the last report  | `G` | forget host (confirmed)           |
| `R` | local link rejects the last report  | `C` | next locale (runtime locale swap) |
| `A` | toggle auto-accept (off by default) |     |                                   |

Verifying the PWA is a human check, so it is a button on the `verifyPwa` screen (Confirm / Cancel), never an automatic result. Auto-accept is **off by default**: the mock link answers nothing until you press `N` (accept) or `R` (reject), so the `paired` screen, a report in flight (busy) and an unknown outcome are all visible. Press `A` to have the mock link accept every report immediately.

Dim and Settings are drawn but inert in this slice; settings and power belong to PBW-121.

## Tests

From `watch/`:

```sh
ctest --preset host-debug                    # everything
ctest --preset host-debug -L bootstrap       # pins, generators, fonts, SDL window
ctest --preset host-debug -L hid             # controller, gestures, HID report contract
ctest --preset host-debug -L view            # screens, geometry, SDL input, CLI
ctest --preset host-debug -L screenshot      # 51 named fixtures + manifest + comparator
cmake --build --preset host-debug --target i18n-check
```

### Screenshot gate

`watch.screen.<es|en|pt>.<fixture>` captures the fixture twice in fresh processes (the decoded pixels must be identical), then compares it with the approved PNG at native resolution, with no resize or crop. `tests/simulator/compare-screenshot.py` marks a pixel unmatched when no pixel within **2 px** of the other image has a channel delta ≤ **32**. Both directions count. The gate needs **≤ 5 %** unmatched overall and **≤ 15 %** in each authored critical region (`tests/simulator/screens.json`: status, strip, cards, footer, or hero, copy and actions on message screens).

These are ceilings. A failure is a real difference in colour, layout, state or copy: fix the renderer, or change an approved reference only with design sign-off. Nothing rebaselines automatically, and `tests/simulator/test_comparator.py` proves that a 6 px shift, a missing control, a wrong colour, an extra element and a dimension change all fail. Semantics (copy, geometry, input guards, no score or ACK widgets) are checked separately in `-L view`, because a pixel tolerance cannot prove them.

Failures write `actual`, `expected`, `diff` and a `report.json` with the mismatch counts into `build/host-debug/screenshot-artifacts/`. CI uploads that folder.

Latest local result (macOS): 51/51 pass; worst global 0.92 % unmatched and worst region 3.04 %.

## CI

The `watch_host` job in `.github/workflows/ci.yml` runs on `ubuntu-24.04` when `watch/**` or the workflow changes, builds, runs every label with `--no-tests=error`, and uploads the captures. The aggregate `CI` job fails if it fails. Web-only and docs-only changes skip it.

## Layout

```
cmake/ CMakePresets.json   host build and pinned dependencies
src/core|application|ports controller, gestures, ports (no LVGL, no SDL)
src/ui/                    presenter, theme, components (vector icons), screens, i18n
targets/simulator/         SDL display, mock link, scenarios, CLI, lv_conf.h
tools/i18n|fonts/          catalog and token generators, pinned font assets
tests/                     bootstrap, core, application, contracts, view, simulator
docs/                      PRDs, design, toolchain handoff
```

## Limitations

- Host only. No ESP-IDF target, no BLE, no physical watch or iPad evidence.
- Icons are hand-drawn vector strokes close to the design; they are not the design's exact glyph masks.
- Linux CI was not run locally; the Linux image gate depends on the same pinned fonts and software renderer.
- Dimmed, asleep, settings, mode and synchronized screens are other slices.
