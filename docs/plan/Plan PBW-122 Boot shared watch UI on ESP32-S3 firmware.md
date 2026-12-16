# PBW-122 — [Watch P1] Boot shared watch UI on ESP32-S3 firmware

## Task analysis

- **Objective:** Deliver slice 09. Add the first product firmware tree, `watch/targets/firmware/`. It builds the **same** `src/core`, `src/application`, `src/ui` and generated catalogs, tokens and fonts as the simulator, for the Waveshare ESP32-S3-Touch-AMOLED-2.06 on the pinned toolchain (ESP-IDF v5.5.5 `b774170f…`, BSP `waveshare/esp32_s3_touch_amoled_2_06` 2.0.1, LVGL 9.5.0, `esp_lvgl_port` 2.9.3). The firmware:
  - boots to the shared UI, disarmed;
  - shows faults disarmed;
  - routes touch, display power, PMIC battery and touch wake through BSP-backed adapters behind the existing ports;
  - persists only the validated `Settings` record in NVS.

  CI builds versioned, checksummed artifacts, and the repo documents flash and recovery. React remains the only scoring authority. This slice adds no BLE HID (slice 10), no scoring, sync or network code, and no physical evidence (slice 11, **NOT RUN**).

- **Dependencies:**
  - PBW-121 is merged (`e1c567d`). It delivered `core/settings`, the `SettingsStore` and `DisplayPower` ports, the display state machine, battery input, and the `startup`/`hwfail`/settings/power fixtures. This slice reuses all of them.
  - PBW-116 pins are the source of truth (`watch/docs/toolchain-handoff.md`, `tools/toolchain-smoke/run.sh`, `vendor-lvgl-demo.dependencies.lock`).
  - Local toolchain checked while planning: `~/Documents/Thiago/Repos/esp-idf` is at tag `v5.5.5`, commit `b774170ff46c393eeb5e495ea37936038d3f4f4f`. `~/.espressif` holds the `xtensa-esp-elf` tools and the `idf5.5_py3.13_env`. The BSP 2.0.1 sources are in the component-manager cache. `IDF_PATH` is unset by default, so the build script sets it.
  - The hardware is not a dependency.
  - `docs/agents/completion-first.md` is still absent, so the Linear ACs plus slice 09 serve as the scope ledger.
- **System impact:**
  - Changes stay inside `watch/**` and `.github/workflows/ci.yml` (one new job, plus the aggregate gate).
  - Host behaviour, fixtures, catalogs (149 keys), tokens, screenshot policy and coverage thresholds don't change. The host build only gets a CMake refactor: the shared sources and asset generation move into one module so both targets use the same list.
  - No web code, `pnpm complete-check` scope or iPadOS 17.7 minimum changes.

## Approach

- **Solution:** Two layers inside `targets/firmware/main/adapters/`.
  - **Portable layer** (plain C++17, no ESP-IDF headers, compiled by host CTest with fakes). It implements the existing ports and the boot and fault policy over tiny driver interfaces:
    - `KvStore` (blob get/set/commit) for NVS.
    - `PanelDriver` (brightness %, panel on/off) for display power.
    - `PmicReader` (register read) for battery.
    - `TouchSource` (sampled points) for touch.
    - `BootDeps` (init steps) for boot.
  - **ESP layer.** Thin `esp_*.cpp` files implement those driver interfaces with NVS, the BSP, `esp_lcd_touch`, I²C and `esp_timer`. They contain no policy.
  - **Composition root.** `app_main.cpp` mirrors `SimApp`. It runs one UI task that owns `RemoteController` + `UiHost` + LVGL (under `lvgl_port_lock`). Touch samples, battery polls and ticks are posted into that task (ARCH §8.1/§8.2).
- **Why this is the simplest fit:** It follows the host pattern that already exists: ports plus memory/recording fakes, with all policy in host-tested code. The edge cases (corrupt NVS, missing battery, init failures, unsafe power transitions) can be proven in CTest without hardware or an emulator. Only thin glue stays unverified until slice 11.
  - _Rejected:_ the `espressif/idf` Docker image for CI. Its bundled Python and the missing Node don't match the pinned `idf5.5_py3.13_env` and the `lv_font_conv` Node 24.14.1 that the shared asset generators need. Cloning IDF at the pinned commit and running `install.sh esp32s3` reproduces the recorded local setup exactly, with the same script locally and in CI.
  - _Rejected:_ building from LVGL's indev. Touch is read by our router and fed to `UiHost::pointer` so the controller sees every pointer first, which keeps the PBW-121 wake rule in one place.
- **Components to modify/create:**
  - **Shared build:** `watch/cmake/version.cmake` (new, `PADEL_WATCH_VERSION 0.1.0`, the single version source); `watch/cmake/shared-ui.cmake` (new: shared source list, i18n/token/font generation function, font fetch); `watch/CMakeLists.txt`; `watch/targets/simulator/CMakeLists.txt` (consumes the module, no behaviour change).
  - **Firmware tree:** `watch/targets/firmware/{CMakeLists.txt, sdkconfig.defaults, partitions.csv, dependencies.lock, README.md}`, `main/{CMakeLists.txt, idf_component.yml, app_main.cpp}`, `main/adapters/*`, `components/padel_shared/CMakeLists.txt`.
  - **Tooling:** `watch/tools/firmware/{build.sh, package.py}`.
  - **Tests:** `watch/tests/firmware/*` (new label `firmware`), `watch/tests/bootstrap/{test_pins.py, test_firmware_config.py}`, `watch/tests/CMakeLists.txt`.
  - **CI:** `.github/workflows/ci.yml` (`watch_firmware` job).
  - **Docs:** `watch/docs/firmware-flash.md` (new), `watch/docs/toolchain-handoff.md`, `watch/docs/simulator-setup.md` §3/§5, `watch/README.md`.

### Behaviour contract (decisions the implementer must not re-derive)

| Topic                    | Rule                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                       |
| ------------------------ | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Boot order (ARCH §8.1)   | 1. Logging. 2. Open the settings NVS partition. 3. BSP I²C, then display (`bsp_display_new` + `lvgl_port_init/add_disp`, **no BSP touch indev**), then touch (`bsp_touch_new`), then PMIC probe. 4. Create the controller with the NVS store, the RAM bond store, the panel power and the HID stub. `start()` loads and sanitizes settings, so the locale and brightness are known before the first frame. Build `UiHost`; the first frame is `startup`. 5. Report the transport result. No command is possible before an explicit 900 ms arm (unchanged controller rule). |
| Fault policy             | **Display/LVGL init fails** (`E-LCD01`): no UI is possible. Log the code on serial, never initialize the transport, never arm, idle with USB/serial alive for recovery. **Touch fails** (`E-TP01`): `TransportEvent::InitFailed{code}` goes to the controller, which shows `hwfail` disarmed; transport isn't initialized; Retry runs `esp_restart()`, a clean disarmed boot. **PMIC probe fails or no battery** (`E-PM01`, logged): boot continues; `onBattery(nullopt)` shows battery unavailable `—`, never an invented level. **Settings partition fails**: see NVS.   |
| HID transport this slice | `UnavailableHidTransport`. `initialize()` posts `Initialized`, so the controller reaches `NoBond` (`pair` screen) with no bond. `startPairing` posts `PairingFailed{pairingId, code "E-HID00"}` and opens no radio. Every other call is a logged no-op. The BLE stack and bonds arrive in slice 10. The firmware `BondStore` is RAM-only and always empty: authorization is never written by app code (see **Q1**).                                                                                                                                                        |
| NVS layout               | A dedicated NVS partition `padelcfg` (`partitions.csv`) with namespace `settings` and a single blob key `v5`. Only `NvsSettingsStore` writes, only through `KvStore`. The default `nvs` partition (PHY/BLE stack, bonds later) is never opened, erased or written by app code in this slice.                                                                                                                                                                                                                                                                               |
| Blob codec               | Little-endian fields: `magic "PBS1"`, `u16 codecVersion=1`, `i32 schemaVersion`, the four `i32` display fields, `u8 len + locale bytes (≤16)`, `u8 len + mode bytes (≤16)`, then `crc32` over everything before it. Decode returns `nullopt` on short, long, bad-magic, bad-CRC, over-length string or non-UTF-8/NUL strings. Decode never validates ranges: `core::sanitize` stays the only validator (PBW-121 contract).                                                                                                                                                 |
| Corrupt NVS              | Blob missing or undecodable → `load()` returns `nullopt` → defaults (the PBW-121 path). Load **never** writes back or erases. `nvs_flash_init_partition("padelcfg")` returning `NO_FREE_PAGES`/`NEW_VERSION_FOUND` → erase **only** `padelcfg` once, re-init, log `E-NV01`. Any other init/open failure → the store runs degraded: `load` gives `nullopt` and `save` gives `false`, so the existing `settings.save_failed` toast and session-only value apply. Never erase the whole flash or the `nvs` partition.                                                         |
| Save                     | Synchronous `set_blob` + `commit` on the UI task (a ≤64 B record, explicit picks only, never per tap). Any error → `false`. Timing goes in slice 11 evidence.                                                                                                                                                                                                                                                                                                                                                                                                              |
| Display power            | `PanelPower` implements `DisplayPower`. `Bright`/`Dimmed` → panel on, then `bsp_display_brightness_set(p)`. `Asleep` → brightness 0, then panel off (`esp_lcd_panel_disp_on_off(false)`); touch stays powered and polled. If any driver call fails → log `E-LCD02` and invoke the fault hook. The root maps that hook to `controller.lock()` (disarm, cancel gesture, leave Settings). A failed wake therefore never leaves an armed watch with a dark or unknown panel. No light or deep sleep, and no `esp_*_sleep_*` calls (ARCH §8.3).                                 |
| Wake routing             | Touch is the only wake source this slice. `TouchRouter` turns 10 ms samples into `PointerEvent` Down/Move/Up per touch id and feeds `UiHost::pointer` in every display state, so the controller's existing wake classification decides. A touch read error while pointers are down → `Cancel` for each and no further events until a clean release. Whether FT3168 reports touches with the panel off is **NOT RUN** (slice 11); a PMIC power-key wake is an observation only.                                                                                             |
| Battery                  | `BatteryMonitor` polls the AXP2101 every 5 s and runs **read-only**: battery-present bit and fuel-gauge percent, with register addresses cited from the AXP2101 datasheet / vendor example at the pinned vendor commit. An I²C error, no battery, or a value outside 0–100 → `nullopt`. A change → `controller.onBattery`. The monitor writes no rail, charger or IRQ configuration (vendor/OTP defaults stay). If the gauge needs an enable bit, stop and raise it (**Q2**).                                                                                              |
| Version                  | `cmake/version.cmake` is the single source: host `PADEL_WATCH_VERSION` (About `v0.1.0`) and ESP-IDF `PROJECT_VER` both read it. Artifact name: `padel-watch-fw-v<ver>-<shortsha>`.                                                                                                                                                                                                                                                                                                                                                                                         |
| LVGL config              | The registry `lvgl/lvgl` 9.5.0 uses Kconfig from `sdkconfig.defaults`. The options the shared UI relies on must match the simulator `lv_conf.h`: `LV_FONT_MONTSERRAT_14` (default font), `LV_USE_LINE`, `LV_USE_DRAW_SW`, UTF-8 text, asserts. The rest differs on purpose: colour depth 16 (panel RGB565), CLIB malloc with PSRAM, `LV_USE_OS` per `esp_lvgl_port`.                                                                                                                                                                                                       |

## Steps

1. **Single shared build module and version (WP-05/08).**
   - Create `cmake/version.cmake` and include it from `watch/CMakeLists.txt` (`project(padel_watch VERSION ${PADEL_WATCH_VERSION})`).
   - Move into `cmake/shared-ui.cmake`, from `targets/simulator/CMakeLists.txt`:
     - `PADEL_SHARED_SOURCES` (the current `padel_ui` + `padel_i18n` source list);
     - a function `padel_add_shared_assets(GEN_DIR PYTHON FONT_SRC_DIR)` that declares the i18n/token/font custom commands and returns the output lists.
   - The simulator CMake consumes the module, with byte-identical generated outputs.
   - Tests (fast gate): `cmake --preset host-debug && cmake --build --preset host-debug && ctest --preset host-debug`. Everything passes with no test edits, which proves no host behaviour change. The new `tests/bootstrap/test_firmware_config.py::test_version_single_source` asserts the host `project()` version and the firmware `PROJECT_VER` both come from `version.cmake`.

2. **Portable firmware adapters and boot policy, host-tested (WP-05/07).**
   - Add these to `targets/firmware/main/adapters/`, with no ESP-IDF includes:
     - `kv_store.h`, `settings_codec.{h,cpp}` and `nvs_settings_store.{h,cpp}` (implements `ports::SettingsStore` over `KvStore`);
     - `panel_power.{h,cpp}` (implements `ports::DisplayPower` over `PanelDriver` + fault hook);
     - `battery_monitor.{h,cpp}` (over `PmicReader`);
     - `touch_router.{h,cpp}` (over `TouchSource` samples → `PointerEvent`);
     - `unavailable_hid_transport.h`;
     - `ram_bond_store.h`;
     - `boot_sequence.{h,cpp}` (runs `BootDeps` steps in contract order, maps failures to the fault policy, returns `BootOutcome`);
     - `fault_codes.h`.
   - Add `tests/firmware/` with fakes `fake_kv_store.h` (missing/corrupt/write-fail/commit-fail/open-fail, write log), `fake_panel_driver.h`, `fake_pmic.h`, `fake_touch_source.h` and `fake_boot_deps.h`.
   - Reuse `ManualClock`, `FakeHid`, `MemoryBondStore`, `RecordingDisplayPower` and the settings/power scenario helpers from `tests/application` and `tests/support/harness.h`.
   - Register a `padel_firmware_portable` library and `watch.firmware.*` tests under the new label `firmware` in `tests/CMakeLists.txt`. It's included in the default `ctest --preset host-debug`, so CI `watch_host` runs it with no job change.
   - Tests:
     - `watch.firmware.settings_codec`:
       - round-trip of each locale and every option value;
       - truncated, extended, bad-magic, bad-CRC, over-length, NUL/invalid-UTF-8 strings and `codecVersion≠1` all give `nullopt`;
       - an out-of-range but well-formed record decodes raw and `sanitize` fixes it (the codec isn't a validator);
       - deterministic bytes.
     - `watch.firmware.nvs_store`:
       - first boot (missing) → defaults with 0 writes;
       - corrupt blob plus a `MemoryBondStore` bond → defaults, bond kept, `forget()` count 0, still 0 writes;
       - pick → exactly one `set_blob("v5")` + commit;
       - set or commit failure → `save` false → `settings.save_failed` feedback; a restart returns the last durable value (reuses the PBW-121 `settings` scenarios with the NVS store in place of the memory store);
       - open failure → degraded store;
       - a full scripted session (pair-free boot, Settings picks, locale change, the arm/attempt paths driven through `FakeHid`) writes **only** key `v5` in namespace `settings`, and every decoded blob equals `toStored(sanitized settings)`. No score, command, attempt, arm, link or peer data is written.
     - `watch.firmware.panel_power`:
       - exact driver call order for Bright/Dimmed/Asleep and the duplicate suppression already in the controller;
       - a driver failure on wake while armed → fault hook → the controller ends disarmed with the gesture cancelled;
       - a failure on sleep → already disarmed, stays so;
       - integration: armed → 300 s → `apply(Asleep)` happens only after `state().armed == false` (power transition while unsafe).
     - `watch.firmware.battery`:
       - present + 82 % → 82;
       - battery absent, I²C error, 255/101 → `nullopt` (unavailable `—`);
       - crossing ≤15 % → one `battery.low` toast (PBW-121 rule);
       - no PMIC writes are ever issued.
     - `watch.firmware.touch_router`:
       - single and two-finger Down/Move/Up mapping;
       - a read error mid-touch → `Cancel` for each pointer and no tap emitted;
       - a wake touch while Asleep reaches the controller and is swallowed (PBW-121 `power` scenario through the router);
       - no event is synthesized without a sample.
     - `watch.firmware.boot`:
       - order (storage before display, settings loaded before the first publish, locale from NVS for es-ES/en/pt-BR);
       - display fail → `BootOutcome::NoUi`, transport `initialize` count 0, never armed;
       - touch fail → phase `InitFailed`, code `E-TP01`, disarmed, transport not initialized; the `hwfail` view model shows `startup.hardware_error_code` with `E-TP01` in all three locales;
       - PMIC fail → boots to `NoBond` with battery unavailable;
       - storage fail → defaults plus degraded save;
       - the stub transport reaches `NoBond`, and pairing → `PairFailed` with no other transport call.
     - `tests/bootstrap/test_firmware_config.py::test_portable_adapters_have_no_idf_includes` asserts none of these files includes `esp_*`, `nvs*`, `freertos/*` or `driver/*`.

3. **ESP-IDF project, BSP glue and composition root (WP-05/07).**
   - Create `targets/firmware/`:
     - `CMakeLists.txt`: `include(../../cmake/version.cmake)`, `PROJECT_VER`, `EXTRA_COMPONENT_DIRS components`.
     - `sdkconfig.defaults`: start from the vendor `02_lvgl_demo_v9` defaults at the pinned vendor commit `3de8684…` (cite it in a header comment). Set `CONFIG_IDF_TARGET="esp32s3"`, 32 MB flash, PSRAM per vendor, custom partition table, the LVGL Kconfig per the contract, C++ exceptions off, and `-Werror` kept.
     - `partitions.csv`: vendor layout plus the `padelcfg` NVS partition (≥ 0x6000 / 3+ pages), offsets non-overlapping and documented.
     - `main/idf_component.yml`: exact pins `waveshare/esp32_s3_touch_amoled_2_06: "2.0.1"`, `lvgl/lvgl: "9.5.0"`, `espressif/esp_lvgl_port: "2.9.3"`, `idf: "5.5.5"`.
     - `dependencies.lock`: generated once, committed.
     - `components/padel_shared/CMakeLists.txt`: `idf_component_register` over `PADEL_SHARED_SOURCES` + the generated outputs from `padel_add_shared_assets`, using IDF's `PYTHON` and the same `padel_fetch_font_assets` lock (which fetches over the network on first configure, like the host). Depends on the `lvgl__lvgl` component.
   - In `main/adapters/`, add the ESP layer:
     - `esp_kv_store.cpp`, the **only** file calling `nvs_*`, which also does the init/erase-`padelcfg`-only rule;
     - `esp_panel_driver.cpp` (`bsp_display_brightness_set`, `esp_lcd_panel_disp_on_off`);
     - `esp_pmic_reader.cpp` (`i2c_master` device on `bsp_i2c_get_handle()`, read-only);
     - `esp_touch_source.cpp` (`esp_lcd_touch_read_data`/`get_coordinates`);
     - `esp_clock.cpp` (`esp_timer_get_time()/1000`);
     - `esp_boot_deps.cpp`.
   - In `main/app_main.cpp`: run `BootSequence`, then a UI task that every 10 ms does touch poll → `UiHost::pointer`, `controller.tick()`, `ui.refresh(now)` under `lvgl_port_lock`, plus a 5 s battery poll. Retry → `esp_restart()`. Log heap and stack high-water at boot (NFR-12 instrumentation; the measured numbers are slice 11).
   - Add `tools/firmware/build.sh [OUT_DIR]`. It:
     - checks that `IDF_PATH` is at the pinned commit (same constants as `run.sh`);
     - sources `export.sh`;
     - checks `idf.py --version`, Node 24.14.1 and Python 3.13.x;
     - runs `idf.py -C watch/targets/firmware -B <build> build` (no `set-target`: the target comes from `sdkconfig.defaults` on a clean build dir);
     - fails if `dependencies.lock` changed;
     - calls `package.py`.
   - Tests:
     - Local: `IDF_PATH=~/Documents/Thiago/Repos/esp-idf watch/tools/firmware/build.sh` PASS from a clean build dir. Record the step count, the app size and the partition fit (`idf.py size`) in the handoff.
     - `test_firmware_config.py`:
       - `idf_component.yml` pins equal the handoff pins, and equal the versions in the firmware `dependencies.lock`;
       - the LVGL Kconfig parity list against the simulator `lv_conf.h`;
       - `padelcfg` exists and partitions don't overlap;
       - boundary greps: `nvs_` only in `esp_kv_store.cpp`; no `esp_deep_sleep`/`esp_light_sleep`; no `nvs_flash_erase(` without a partition; no `erase_flash` in scripts or docs commands; no score/ACK identifiers in `targets/firmware`;
       - `build.sh` IDF pins equal `run.sh`.
     - `test_pins.py` gains the firmware lock rows.

4. **Artifact packaging, CI job and recovery docs (WP-08).**
   - `tools/firmware/package.py BUILD_DIR OUT_DIR` copies:
     - `bootloader/bootloader.bin`, `partition_table/partition-table.bin`, `padel_watch.bin`, `padel_watch.elf` and `.map`;
     - `flasher_args.json`, `flash_args`;
     - the effective `sdkconfig` (it holds no secrets);
     - `dependencies.lock`.
   - It writes `build-info.json` with version, git SHA, IDF tag/commit, BSP/LVGL/port versions, chip, flash size, offsets from `flasher_args.json`, and app size and free bytes. It writes `SHA256SUMS`, and fails if any expected file is missing.
   - Add CI `watch_firmware` (ubuntu-24.04, `needs: detect_changes`, `if: watch_changed`, `working-directory: watch`):
     - checkout;
     - setup-node `${{ env.NODE_VERSION }}`, setup-python 3.13.7;
     - `actions/cache` for `~/.espressif` keyed on the IDF commit + `espidf.constraints.v5.5.txt` hash, and the component-manager cache keyed on the firmware `dependencies.lock` hash;
     - shallow clone of ESP-IDF `v5.5.5` with submodules, then verify the commit; `./install.sh esp32s3`;
     - `tools/firmware/build.sh "$RUNNER_TEMP/fw"`;
     - `actions/upload-artifact@v7`, name `padel-watch-fw-v<ver>-${{ github.sha }}`, files = package dir, `retention-days: 30`;
     - step summary with `build-info.json` and `SHA256SUMS`.
   - Add `watch_firmware` to the `ci` job `needs`, with a `FIRMWARE_RESULT` check mirroring `WATCH_RESULT`.
   - Write `docs/firmware-flash.md`:
     - prerequisites;
     - download the artifact and `shasum -a 256 -c SHA256SUMS`;
     - check `build-info.json`;
     - enter download mode (BOOT + RST, per Waveshare docs);
     - confirm the port;
     - **back up the factory image first**: `esptool.py --chip esp32s3 -p <port> read_flash 0 0x2000000 factory-backup.bin`, kept private and never published;
     - flash with `python -m esptool --chip esp32s3 -p <port> -b 460800 write_flash @flash_args` from the artifact dir (or `idf.py -p <port> flash` from a source build);
     - monitor the serial fault codes table (`E-LCD01/02`, `E-TP01`, `E-PM01`, `E-NV01`, `E-HID00`);
     - recovery: reflash the same or a previous artifact, or restore the backup; settings-only reset = `erase_region` of the `padelcfg` offset/size from `build-info.json`, manual only;
     - **never** `erase_flash` and never program eFuses.
   - Update:
     - `toolchain-handoff.md`: the firmware tree pins and results, with hardware rows NOT RUN;
     - `simulator-setup.md` §3: replace "planned" with the real commands, and add §5 checklist rows: boot/display/touch/wake from panel-off, PMIC present/absent, NVS restore after power cycle, size/heap, all NOT RUN;
     - `README.md`.
   - Tests:
     - `tests/firmware/test_package.py` (`watch.firmware.package`, a Python unit test on a fake build dir): every expected file is present, checksums verify, `build-info.json` fields and offsets match `flasher_args.json`, a missing file fails, and no file outside the allow-list (e.g. no `nvs` dump) is included.
     - CI PR run green with the artifact downloadable. Manual: inspect the artifact metadata and follow `firmware-flash.md` up to (not including) flashing.
     - Final gate: full `ctest --preset host-debug` + `pnpm complete-check`.

## Acceptance criteria → evidence

| AC                                                                                                                      | Implemented in step | Proven by                                                                                                                                                                                                                                                                                                                                                                                                               |
| ----------------------------------------------------------------------------------------------------------------------- | ------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| 1a. Pinned target build boots and shows faults disarmed.                                                                | 1, 2, 3             | Local `build.sh` PASS on IDF `b774170f…` plus the CI `watch_firmware` build; `watch.firmware.boot` (order, `E-LCD01` no UI or transport, `E-TP01` → `hwfail` disarmed in 3 locales, PMIC/storage non-fatal, stub → `NoBond`, never armed); `test_firmware_config` pin and lock parity. T-07, T-17, WATCH-01, SIM-05. Physical boot **NOT RUN**.                                                                         |
| 1b. BSP routes touch, display, PMIC and wake.                                                                           | 2, 3                | `watch.firmware.touch_router` (mapping, read-error cancel, wake touch swallowed via controller), `watch.firmware.panel_power` (Bright/Dimmed/Asleep calls, failure → disarm, sleep only after disarm), `watch.firmware.battery` (missing battery/I²C error → unavailable, read-only); ESP glue compiled in the target build. DISP-01–03, WATCH-06/11, T-11/T-41 (host part). Physical wake/PMIC **NOT RUN** (slice 11). |
| 1c. NVS persists validated preferences, not scores, commands or authorization.                                          | 2, 3                | `watch.firmware.settings_codec`, `watch.firmware.nvs_store` (corrupt → defaults with no write and bond kept; write/commit failure → save-failed + durable value on restart; whole-session write log contains only `settings/v5` = sanitized settings); RAM-only bond store; boundary grep (`nvs_` only in `esp_kv_store.cpp`, no whole-flash erase). WATCH-12, I18N-03, T-23, NFR-08. NVS on hardware **NOT RUN**.      |
| 2. Versioned firmware artifacts and recovery/flash steps published through CI; physical wake/PMIC evidence left to lab. | 1, 4                | CI `watch_firmware` uploads `padel-watch-fw-v0.1.0-<sha>` with `SHA256SUMS` + `build-info.json`; `watch.firmware.package`; `version.cmake` single-source test; `docs/firmware-flash.md` (backup, flash, recovery, no erase-flash); handoff and §5 checklist rows marked NOT RUN. NFR-07, SIM-05, T-17, T-26 (CI size part).                                                                                             |
| Visual (ui-spec §8, 410 × 502, 3 locales)                                                                               | —                   | No new screens. Host screenshot gate for `startup`, `hwfail` and the settings/power fixtures stays green unchanged. On-panel comparison is in the lab (NOT RUN).                                                                                                                                                                                                                                                        |

## Risks

- **Shared code may not compile cleanly on Xtensa GCC 14 with `-Werror` and no exceptions.** Fix the warnings in the shared code (keep `-Werror`), and re-run host CTest after every fix. If a fix needs a behaviour change, stop and report it.
- **Asset generation inside the IDF build** (Python env, Node, font fetch). Both targets use one function from `shared-ui.cmake`. `build.sh` checks the Node and Python versions first, so a mismatch fails as BLOCKED, not as a silent different font. Rollback: revert Step 3 only; the host is untouched.
- **The BSP API differs from what the plan assumes** (for example, `bsp_display_new` doesn't expose `lvgl_port` setup without the touch indev). Follow the vendor `02_lvgl_demo_v9` pattern. If the BSP insists on creating an indev, register a no-op indev read and keep our router as the only pointer path. Record the deviation in the handoff.
- **AXP2101 gauge read may need configuration writes.** The plan is read-only, so if the gauge needs an enable bit, battery shows unavailable (safe) until **Q2** is answered.
- **CI time and cache.** The IDF install takes several minutes on a cold cache. The cache keys are pin-based. The job runs only when `watch/**` changes.
- **No physical verification.** Every claim stays host or compile evidence. The handoff, the docs and the PR mark the physical rows **NOT RUN**.

## Observations (not in scope)

- BLE HID, pairing, bond persistence in the stack's `nvs` partition, and the default-partition init policy: slice 10. Physical boot, wake from panel-off, PMIC, NVS power-cycle, size/heap/render latency and on-panel screenshots: slice 11.
- A PMIC power-key or BOOT-button wake fallback, if slice 11 finds that touch can't wake with the panel off.
- Asynchronous NVS save (ARCH §8.2) if slice 11 measures that the synchronous commit blocks touch noticeably.
- GitHub Release attachment of firmware (beyond workflow artifacts) and signing/OTA need an ADR (ARCH §12).
- `watch/AGENTS.md` still says the references are "2× of 410 × 502"; they are native 410 × 502.
- `docs/agents/completion-first.md` is missing.

## Open questions

1. **Q1 — What the firmware shows before slice 10's HID.** Recommended: the `UnavailableHidTransport` boots to `NoBond`/`pair`, and pairing fails at once with `E-HID00`. Consequence: Settings (and so on-device NVS edits) isn't reachable on hardware until slice 10, because Settings opens only from `Main`/`Reconnecting`/`LinkLost`. The host tests still prove NVS. Alternative: report `InitFailed E-HID00` (a `hwfail` screen at every boot). That's more honest about the missing feature, but it looks like a hardware fault.
2. **Q2 — AXP2101 access level.** Recommended: strictly read-only, and battery shows unavailable if the gauge isn't enabled by vendor/OTP defaults. Alternative: allow the single fuel-gauge-enable write, cited from the datasheet/vendor example.
3. **Q3 — Artifact retention.** Recommended: 30-day workflow artifacts on every PR and `main` run. Alternative: also attach to releases (needs a release flow decision).
