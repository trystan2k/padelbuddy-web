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
| `--list-fixtures` | Print the 32 fixture IDs.                                                                       |

`SDL_VIDEODRIVER=dummy` runs the same path with no display (used by CI). Default launch goes through mock startup and the no-bond flow.

Fixtures: `startup hwfail pair pairing paired pairfail pairtimeout verifyPwa lock remoteLocked remote remoteSent remoteBusy remoteNotSent remoteOff lost reconnect`. They use the names of `docs/design/screens/<es|en|pt>/<id>.png`. Settings, power and battery fixtures: `remoteDimmed dimmed asleep settingsRemote settings language brightness dimBrightness dimTimeout sleepTimeout settingsSaveErr about lowbat nobattery modeHidOnly`.

Owner decisions on references: `lock` is reached through arm → sleep → wake touch and compared with `remoteLocked.png`; `dimmed` (the 60 s timer path) is compared with the score-free `remoteDimmed.png` (`dimmed.png` stays a synchronized asset); `settings` is compared with `settingsRemote.png`; `lowbat` and `nobattery` compare only regions of their sync references (`lowbat`: status bar and strip; `nobattery`: status bar only). `settingsAuto` needs the Automatic mode and is deferred to PBW-132.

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

**Settings, display power and battery.** Footer `Dim` dims at once (the arm is kept); `Settings` opens the list (it disarms). Both are real taps. `Back` and `Lock` return to the locked main screen. The list sets language, brightness, dim brightness, dim timeout and sleep timeout; every pick saves at once, and a failed save shows a message and keeps the value for the session only. Connection and Vibration are drawn but inert in this slice. Control mode opens a read-only page: Remote only is the one active option, and Automatic and Synchronized are disabled with "Mode unavailable". The display dims after 60 s of no touch (arm kept) and sleeps after 300 s (disarms); the touch that wakes the screen is eaten whole, and after sleep a separate 900 ms hold re-arms.

More simulator-only keys:

| Key | Mock event                                                     |
| --- | -------------------------------------------------------------- |
| `B` | battery cycle: 82 % → 8 % (low toast) → unavailable (`—`)      |
| `W` | toggle a settings write fault (next picks show the save error) |
| `Z` | reboot: new cold start on the same bond and settings stores    |
| `J` | jump ahead 60 s (to reach dim and sleep without waiting)       |

Firmware Bluetooth: `targets/firmware` pairs and sends the same reports as a real BLE HID keyboard (`Padel Remote-XXXX`, LE Secure Connections with Just Works, bonds kept by the BLE stack). The portable policy (`ble_hid_transport`) is host-tested with a fake radio in `-L firmware`; the ESP glue is compile-checked only, and pairing, reconnect and delivery to an iPad are **NOT RUN**. See [docs/firmware-flash.md](docs/firmware-flash.md).

Persistence is process memory only: the settings store is in RAM, so `Z` proves the restore path but a restart of the process always starts from defaults (or from `--locale`). The firmware persists the same record in NVS (partition `padelcfg`); that path is host-tested with fakes and **NOT RUN** on hardware.

## Tests

From `watch/`:

```sh
ctest --preset host-debug                    # everything
ctest --preset host-debug -L bootstrap       # pins, generators, fonts, SDL window
ctest --preset host-debug -L hid             # controller, gestures, HID report contract
ctest --preset host-debug -L view            # screens, geometry, SDL input, CLI
ctest --preset host-debug -L screenshot      # 96 named fixtures (32 x 3 locales) + manifest + comparator
cmake --build --preset host-debug --target i18n-check
```

### Screenshot gate

`watch.screen.<es|en|pt>.<fixture>` captures the fixture twice in fresh processes (the decoded pixels must be identical), then compares it with the approved PNG at native resolution, with no resize or crop. `tests/simulator/compare-screenshot.py` marks a pixel unmatched when no pixel within **2 px** of the other image has a channel delta ≤ **32**. Both directions count. The gate needs **≤ 5 %** unmatched overall and **≤ 15 %** in each authored critical region (`tests/simulator/screens.json`: status, strip, cards, footer, or hero, copy and actions on message screens).

These are ceilings. A failure is a real difference in colour, layout, state or copy: fix the renderer, or change an approved reference only with design sign-off. Nothing rebaselines automatically, and `tests/simulator/test_comparator.py` proves that a 6 px shift, a missing control, a wrong colour, an extra element and a dimension change all fail. Semantics (copy, geometry, input guards, no score or ACK widgets) are checked separately in `-L view`, because a pixel tolerance cannot prove them.

`lowbat` and `nobattery` use an explicit **regions-only** mode: the unchanged 15 % ceiling applies to their authored regions only, because their sync references show a score the HID build never has. `lowbat` compares the status bar `[0,0,410,48]` and message strip `[0,48,410,28]`. `nobattery` compares the **status bar only**: its reference strip is sync match content ("SET 2", "SETS / GAMES"), which a HID-only build can't show, so the strip comparison is deferred to the sync slice (owner decision). The comparator allows the mode for those two fixtures and rejects it for any other; `test_comparator.py` proves both. Semantic checks in `-L view` cover the rest of those frames, including the dash and the empty outline.

Failures write `actual`, `expected`, `diff` and a `report.json` with the mismatch counts into `build/host-debug/screenshot-artifacts/`. CI uploads that folder.

Latest local result (macOS): all screenshot fixtures pass.

`fonts.check` also prints the generated font asset sizes (host evidence for NFR-12 / T-26). The firmware app image size comes from `build-info.json`; firmware heap and stack use are **NOT RUN**.

## CI

The `watch_host` job in `.github/workflows/ci.yml` runs on `ubuntu-24.04` when `watch/**` or the workflow changes, builds, runs every label with `--no-tests=error`, and uploads the captures. The aggregate `CI` job fails if it fails. Web-only and docs-only changes skip it.

The `watch_firmware` job runs on the same trigger. It clones ESP-IDF `v5.5.5` at the pinned commit, runs `tools/firmware/build.sh` (clean ESP32-S3 build, then `tools/firmware/package.py`) and uploads `padel-watch-fw-v<version>-<sha>` (binaries, `SHA256SUMS`, `build-info.json`) as a workflow artifact kept for 30 days. The aggregate `CI` job also fails if it fails. To flash an artifact or recover a watch, see [docs/firmware-flash.md](docs/firmware-flash.md) (back up first, never erase the whole flash). Hardware behaviour is **NOT RUN**.

## Layout

```
cmake/ CMakePresets.json   host build and pinned dependencies
src/core|application|ports controller, gestures, ports (no LVGL, no SDL)
src/ui/                    presenter, theme, components (vector icons), screens, i18n
targets/simulator/         SDL display, mock link, scenarios, CLI, lv_conf.h
targets/firmware/          ESP-IDF project (ESP32-S3): BSP/NVS adapters, boot, shared UI
tools/i18n|fonts/          catalog and token generators, pinned font assets
tools/firmware/            build.sh (pinned IDF build) and package.py (artifact)
tests/                     bootstrap, core, application, contracts, view, simulator
docs/                      PRDs, design, toolchain handoff
```

## Limitations

- The firmware builds in CI but has not run on a physical watch (**NOT RUN**). No BLE HID yet (the firmware pairing screen fails with `E-HID00`), no physical watch or iPad evidence.
- Icons are hand-drawn vector strokes close to the design; they are not the design's exact glyph masks.
- Linux CI was not run locally; the Linux image gate depends on the same pinned fonts and software renderer.
- Mode, connection, set-up and synchronized screens are other slices; so are `settingsAuto` (PBW-132).
- Panel brightness is simulated: bright frames always draw at full intensity, and dim is a black scrim. The real PWM/AMOLED levels and the display-wake path are hardware work (**NOT RUN**).
