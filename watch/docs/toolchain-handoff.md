# Padel Watch Remote — toolchain handoff (PBW-116)

Pins for the host SDL2 simulator and the Waveshare ESP32-S3 firmware toolchains. **Host-only evidence, 2026-12-15. No physical-device validation: every hardware row below is NOT RUN.** Setup steps live in [simulator-setup.md](simulator-setup.md); this file is the record of what was pinned and proven.

`run.sh` enforces every host version in the table below (cmake, ninja, pkgconf, SDL2, Python, Node, clang), the commit SHAs, the vendor lock and the full font hash; a mismatch fails the run (BLOCKED until the pin is reviewed and bumped). Homebrew cannot install old versions, so the host pins are enforced, not installed.

Reproduce everything from clean: `IDF_PATH=<ESP-IDF v5.5.5 checkout> watch/tools/toolchain-smoke/run.sh [WORKDIR]` (needs network). Result on the inspected Mac: **ALL PASS**.

## Pins

| Layer                   | Pin                                                                                                                                 | Source of truth                                                                    |
| ----------------------- | ----------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------- |
| ESP-IDF                 | `v5.5.5`, commit `b774170ff46c393eeb5e495ea37936038d3f4f4f`                                                                         | `run.sh` verifies the commit                                                       |
| Xtensa compiler         | `xtensa-esp-elf` 14.2.0_20260121 (GCC 14.2.0), gdb 17.1_20260402, openocd-esp32 v0.12.0-esp32-20260424                              | `~/.espressif/tools` via `install.sh esp32s3`                                      |
| ESP-IDF Python          | 3.13.7 env `idf5.5_py3.13_env`; constraints `espidf.constraints.v5.5.txt`                                                           | `~/.espressif`                                                                     |
| Vendor board repo       | `waveshareteam/ESP32-S3-Touch-AMOLED-2.06` @ `3de8684cc3b27a8b6aa920157ecf399287528181`                                             | `run.sh`                                                                           |
| Vendor BSP              | `waveshare/esp32_s3_touch_amoled_2_06` 2.0.1 (manifest `^2.0.0`); panel `waveshare/esp_lcd_sh8601` 2.0.0                            | `tools/toolchain-smoke/vendor-lvgl-demo.dependencies.lock` (full component hashes) |
| Firmware LVGL           | `lvgl/lvgl` **9.5.0** (registry), `espressif/esp_lvgl_port` 2.9.3                                                                   | same lock                                                                          |
| Host LVGL               | tag `v9.5.0`, commit `85aa60d18b3d5e5588d7b247abf90198f07c8a63` — **same version as firmware**                                      | `run.sh`                                                                           |
| Host LVGL port          | `lvgl/lv_port_pc_vscode` branch `release/v9.5` @ `618e9c78dbbf48f5a4e0e3039bd43644e18f037e`; its `lvgl` submodule moved to `v9.5.0` | `run.sh`                                                                           |
| Host build tools        | CMake 4.5.1, Ninja 1.13.2, pkgconf 3.0.11, AppleClang 21.0.0 (arm64, macOS 27.0.1), Python 3.13.7                                   | Homebrew / Xcode CLT                                                               |
| SDL2                    | `sdl2-compat` 2.32.74 (Homebrew `sdl2`), found by `find_package` and pkg-config                                                     | `pkg-config --modversion sdl2`                                                     |
| Font generator          | `lv_font_conv` **1.5.3** via `npx lv_font_conv@1.5.3` on Node 26.15.0                                                               | `run.sh`                                                                           |
| Font input (smoke only) | `lvgl/scripts/built_in_font/Montserrat-Medium.ttf`, sha256 `421f26b2…cbed53`                                                        | product font and subset get chosen with the UI build (PBW-120)                     |
| Esp-emu (optional)      | 1.5.0, SHA256SUMS verified                                                                                                          | [simulator-setup.md](simulator-setup.md) §4                                        |

## Results

| Check                                                                                           | Result  | Notes                                                                                                                                                                                                                                                                                                     |
| ----------------------------------------------------------------------------------------------- | ------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Vendor LVGL demo (`examples/esp-idf/02_lvgl_demo_v9`) builds for ESP32-S3 on ESP-IDF v5.5.5     | PASS    | Clean build, 2060 steps, 0x1444e0 bytes (84% of the 8 MB app partition free). Vendor `sdkconfig.defaults` was written for IDF 5.4.0; v5.5.5 builds it unchanged.                                                                                                                                          |
| Isolated HID example (ESP-IDF `esp_hid_device`) builds for ESP32-S3                             | PASS    | Stock example, Bluedroid BLE HID, default 2 MB flash layout, **not the board BSP**. Proves the HID stack builds on this IDF, not that it runs on the board.                                                                                                                                               |
| SDL2 host build, LVGL v9.5.0                                                                    | PASS    | Ninja, `bin/main` produced. Earlier smoke at LVGL 9.6.0-dev (`lv_port_pc_vscode` `main`) **did not match** the vendor 9.5.0 pin; fixed by the `release/v9.5` port branch.                                                                                                                                 |
| Font generation reproducible                                                                    | PASS    | Two clean runs, same arguments and relative paths, identical sha256 `8a4b2073d8d3c0593b1bf8e42b8fbd732fe0acfaf2c83e25531fc38fa6c25b0d` (28 px, 4 bpp, U+0020–007E, U+00A0–00FF, U+0100–017F).                                                                                                             |
| Generated font compiles for host and ESP32-S3                                                   | PASS    | `clang` (host) and `xtensa-esp32s3-elf-gcc` against the same LVGL 9.5.0 headers.                                                                                                                                                                                                                          |
| Emulator boot and NimBLE `bleprph`                                                              | PASS    | See [simulator-setup.md](simulator-setup.md) §4; not HID, pairing or radio.                                                                                                                                                                                                                               |
| Product firmware `watch/targets/firmware/` builds for ESP32-S3 on ESP-IDF v5.5.5                | PASS    | PBW-122: `tools/firmware/build.sh` from a clean dir, same shared UI sources as the simulator, own `dependencies.lock` (BSP 2.0.1, LVGL 9.5.0, `esp_lvgl_port` 2.9.3). App image 848064 bytes (0xcf0c0) in the 4 MB `factory` partition (about 80% free). CI job `watch_firmware` runs the same script.    |
| Firmware artifact `padel-watch-fw-v<version>-<sha>` (binaries, `SHA256SUMS`, `build-info.json`) | PASS    | `tools/firmware/package.py`, unit-tested (`watch.firmware.package`); CI uploads it for 30 days. Flash and recovery: [firmware-flash.md](firmware-flash.md).                                                                                                                                               |
| Node pin moved 24.14.1 → 26.15.0 (2026-12-17)                                                   | PASS    | Re-run on Node 26.15.0: nine `pb_font_*.c` sha256 unchanged, smoke font hash `8a4b2073…c25b0d` unchanged, host simulator build and 130 ctest, product firmware build with the same 1348976-byte app image and `dependencies.lock` unchanged. `run.sh` steps 1–3 were not re-run; they do not invoke Node. |
| Flash, boot, display, touch, PMIC, NVS, BLE radio, iPad pairing on the Waveshare board          | NOT RUN | No hardware used. Physical validation belongs to the lab checklist in simulator-setup.md §5.                                                                                                                                                                                                              |

## Gotchas

- `lv_font_conv` writes the **output path and file name** into the generated header (`Opts:` line and include guard). Run it with the same relative `-o` name from a fixed directory, or hashes differ. The code itself is identical.
- `lv_port_pc_vscode` is tied to an LVGL release by branch: `main` tracks LVGL master and its `lv_conf.h` breaks CMake config on 9.5.0 (`generate_cmake_variables.py` `IndexError`). Use `release/v9.5` and check out the `v9.5.0` tag in the submodule.
- Vendor demo pulls registry components on first build; the committed lock pins them and `run.sh` fails when the lock drifts.
- ESP-IDF 5.5.5 emits a CMake `CMP0225` author warning with CMake 4.5.1; harmless.
- `export.sh` must be sourced per shell; `idf.py create-project` has no `--target`.

## Edge cases

- **Missing SDL2 build metadata:** `run.sh` prints `pkg-config --modversion sdl2` and CMake finds `SDL2` through `find_package`; absence fails the host step, not silently.
- **Mismatched LVGL pins:** found and fixed (9.6.0-dev host vs 9.5.0 firmware). `run.sh` asserts both commits.
- **Unavailable vendor component:** not hit. Registry components are fetched by version and checked against `dependencies.lock` hashes; an unreachable registry fails the vendor step as BLOCKED, not PASS.

## Open for later slices

- Product LVGL config (`lv_conf.h`), font faces/subset and token/catalog generators pin with the UI build (PBW-120+).
- Firmware tree `watch/targets/firmware/` with its own `dependencies.lock`: delivered by PBW-122 (build and artifact above; physical boot, wake, PMIC and NVS evidence **NOT RUN**, slice 11). BLE HID and bonds: delivered by PBW-123 (below).
- HID-over-GATT on the actual Waveshare board and iPad: lab, NOT RUN.

## BLE HID (PBW-123)

- Stack: Bluedroid (BLE only) + `esp_hidd`, pinned by ESP-IDF v5.5.5 itself (no new registry component, so `dependencies.lock` is unchanged). `sdkconfig.defaults` enables BLE 4.2 advertising and SMP, disables Classic and BLE 5 extended features.
- Security: LE Secure Connections + bonding with IO capability none, i.e. **Just Works**. The watch has no passkey or numeric-comparison screen, so **first pairing has no man-in-the-middle protection**; the explicit timed pairing window is the only control. Documented, not downgraded silently (ARCHITECTURE §6.2).
- Bonds are in the stack's default `nvs` partition, apart from `padelcfg` settings. Forget removes that one bond only.
- Restricted reconnect is non-discoverable advertising plus a bonded-only gate (a pairing request is refused outside the window, an unknown host is disconnected and its bond removed). A controller whitelist is not used: the iPad connects with a resolvable private address.
- Build: `tools/firmware/build.sh` from a clean dir on ESP-IDF v5.5.5 passes; `dependencies.lock` unchanged. App image 1348976 bytes (0x149570) in the 4 MB `factory` partition (68% free), up from 848064 bytes without the BLE stack. Heap and stack use with the stack running: **NOT RUN**.
- Evidence is compile and host tests only. Pairing, reconnect, subscription timing of the input report (a notification or an indication subscription on the HID service both make the host usable, as in `esp_hidd`; a later unsubscribe is not a link event, the stack then refuses sends and the controller shows not sent or uncertain, with no retry), address resolution of the bonded host (a live link and a stored bond are both named by the identity address from the bond's identity key, else the stack address, so a host on a private address matches its bond; lab to confirm the identity key is in the bond record when authentication completes, and that the stack's `bd_addr` is what removal and disconnect need; a mismatch still fails safe: the host is refused and its bond purged), removal of a bond stored before the first subscribe, the 5 s reconnect security deadline, the 2.5 s in-flight report timeout (if `esp_hidd_dev_input_set` ever never returns, the sender task stays blocked and later reports are refused until restart), report delivery and RF: **NOT RUN** (slice 11).
