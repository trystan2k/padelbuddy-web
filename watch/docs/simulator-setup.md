# Padel Watch Remote — local simulator and emulator prerequisites

Pinned versions and build results: [toolchain-handoff.md](toolchain-handoff.md).

The watch is an **ESP32-S3 device**, not an Apple Watch or Wear OS device. **Install the desktop LVGL/SDL2 toolchain first.** No watchOS/iOS Simulator, Android Studio, ESP-IDF, BLE radio, signing or watch hardware is needed to run the desktop watch simulator.

This checkout has the Phase 1 (score-free HID) desktop simulator under `watch/` — see [../README.md](../README.md) — plus specs and assets; the ESP32-S3 firmware tree (`watch/targets/firmware/`, built in CI, hardware **NOT RUN**) is described in [firmware-flash.md](firmware-flash.md). You can [view the watch fixture screenshots](design/ui-spec.md#8-screen-states), run the simulator, run an upstream LVGL smoke test, and run the existing iPad app separately. `design/reference/Watch.dc.html` references a missing `support.js`; use the checked-in PNGs as the dependable preview.

## 1. Desktop watch simulator — Mac and Linux

| Need                        | Install or configure                                                                                                                                                                                                                             |
| --------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| Git + submodules            | Clone dependencies recursively or run `git submodule update --init --recursive` in the relevant clone. Network access required for initial dependency fetch, not product simulation after setup.                                                 |
| Host C/C++ toolchain        | macOS: Apple Clang and system SDK via Xcode Command Line Tools or existing Xcode. Linux: GCC/G++ or compatible Clang with C++17 support.                                                                                                         |
| CMake + build tool          | CMake and Ninja (or Make for upstream demo). Product minimum and generator get pinned at bootstrap; upstream example documents CMake ≥3.16.                                                                                                      |
| SDL2 development files      | A working SDL2 provider, headers and CMake/pkg-config metadata. Homebrew may resolve `sdl2` to `sdl2-compat`; validate it with a clean compile and launch before locking it. SDL3 alone is not the SDL2 API.                                     |
| Python 3 + generation tools | Python for LVGL configuration/generation; exact catalog/token generator and `lv_font_conv` toolchain pinned with the build. Do not install a global converter now; bootstrap should document pinned inputs, font assets and generation commands. |
| Display                     | Local graphical desktop; use a graphical session or CI display backend selected by bootstrap for screenshot testing. No display is needed for pure reducer/contract tests.                                                                       |

### macOS (Homebrew)

Run `xcode-select --install` only if no working developer tools are configured. Install Homebrew first if absent ([brew.sh](https://brew.sh/)); use its normal `shellenv` setup for your CPU architecture.

```sh
xcode-select -p
clang++ --version
brew install cmake ninja pkgconf sdl2
# Only if Python 3 is missing:
# brew install python
cmake --version
ninja --version
python3 --version
pkg-config --modversion sdl2
```

On the inspected Apple Silicon Mac (macOS 27.0.1, AppleClang 21, Homebrew at `/opt/homebrew`), the step 1 tools were installed and the smoke test below passed on 2026-12-15: Homebrew `cmake` 4.5.1, `ninja` 1.13.2 and `pkgconf` 3.0.11, with Homebrew `sdl2` resolving to `sdl2-compat` 2.32.74. Python 3 must be visible to CMake because LVGL's build parses `lv_conf.h` with it. `idf.py` stays off PATH until an ESP-IDF checkout is activated (section 3). If SDL2 is still not detected, check `brew --prefix`, `brew info sdl2` and active architecture; use the installed provider's CMake prefix/pkg-config metadata. Don't mix Intel and Apple Silicon libraries.

### Debian/Ubuntu

```sh
sudo apt update
sudo apt install git build-essential cmake ninja-build pkg-config python3 libsdl2-dev
pkg-config --modversion sdl2
```

### Run an upstream smoke test now

Use a scratch directory **outside** this repo. This opens LVGL's example, **not Padel Watch Remote**. Upstream default window size can differ from 410 × 502.

```sh
git clone --recursive https://github.com/lvgl/lv_port_pc_vscode.git
cd lv_port_pc_vscode
cmake -S . -B build # add -G Ninja to use the Ninja generator
cmake --build build --parallel
cmake --build build --target run
```

Pass: SDL opens a visible widgets demo and accepts mouse clicks. If configure says SDL2 or LVGL missing, check provider detection and submodules, then reconfigure a clean build directory. This upstream demo has no app scoring, pairing or iPad integration. Commands follow the [upstream LVGL README](https://github.com/lvgl/lv_port_pc_vscode). Result on the inspected Mac, 2026-12-15: **PASS** with the Ninja generator (593 targets); the window is titled LVGL Simulator and shows the widgets demo; mouse clicks accepted. Upstream now carries only the `lvgl` submodule (no separate `lv_drivers`); the SDL2 driver is built into LVGL and switched on by `LV_USE_SDL 1` in `lv_conf.h`, and CMake located SDL2 through `find_package` (`sdl2-compat` ships CMake config), not only pkg-config.

### Run the product simulator

From `watch/` in this repo (details, command line, mock controls and the screenshot gate are in [../README.md](../README.md)):

```sh
cmake --preset host-debug                      # first run fetches the pinned sources (network)
cmake --build --preset host-debug
ctest --preset host-debug --output-on-failure
build/host-debug/bin/padel-watch-sim --locale en
```

- Extra tools: Python 3.13 and Node 24.14.1 (`lv_font_conv` is installed from a lockfile into the build tree); Pillow 13.0.0 is installed from hashed requirements into `build/host-debug/screenshot-venv` for the screenshot gate. Linux packages: `build-essential cmake ninja-build pkg-config git` (SDL2 is built from the pinned source, static, and runs headless with `SDL_VIDEODRIVER=dummy`; an installed SDL2 is an explicit opt-in with `--preset host-debug-system-sdl2`).
- After one successful configure, rebuild without network with `-DFETCHCONTENT_FULLY_DISCONNECTED=ON`.
- Fixtures are selected with `--fixture <id>` and captured with `--capture <png>`; IDs match `design/screens/{es,en,pt}/<id>.png`. The 32 Phase 1 IDs (connection, remote, settings, control mode, power and battery screens) are listed by `--list-fixtures`.
- Smoke path today: 410 × 502 portrait → startup → no bond → pair (mock key `P`) → verify the PWA (button) → locked → hold 900 ms to arm → tap each action and read the stdout intent log (no score). Dim/wake/sleep, settings, battery and locale persistence run on the host: `B` battery, `W` settings write fault, `Z` reboot with the same bond and settings (persistence is process memory, not disk), `J` jump 60 s; `C` switches locale at run time. See [../README.md](../README.md).
- Phase 2 adds sync mocks (`initial`, `p1530`, pending/ACK/NACK, reconnect, `saveFailed`); those fixtures and selectors are not built yet. Mouse is simulated touch; mock scores are supplied by fixture or mock authority, never inferred by firmware.

## 2. Run the iPad side separately

- **Browser/PWA dev:** from web repo root use Node `24.14.1` and pnpm `10.33.0` (`mise.toml`, `package.json`). `pnpm install --frozen-lockfile`, then `pnpm dev` for UI. Use `pnpm exec playwright install` when running browser tests. Use an installable HTTPS deployment or other approved secure production-like origin to verify service worker/offline behavior; a Vite dev tab is not that proof. Before watch code lands, this runs existing scoring, not the watch contract. After implementation, keyboard fixtures can drive A/Q/B/W independently of the desktop watch simulator.
- **iPad Simulator (optional):** full Xcode on macOS, install compatible iOS simulator runtime in Xcode Settings, create/select an iPad device (`xcrun simctl list devices available`). The inspected Mac already has an iOS 26.4 runtime and iPad simulator devices; that runtime cannot establish compatibility at the **iPadOS 17.7** floor. From repo root run `VITE_IS_NATIVE=true pnpm build`, `pnpm exec cap sync ios`, then `pnpm exec cap open ios`. This uses existing `mobile/ios/` project and `dist/client` bundle, avoids invoking the cross-platform version sync helper, and requires initial package resolution. Select `App` scheme and simulated iPad destination, then Run. A simulator normally requires no device provisioning; check generated/sync changes before committing anything.
- **Native connection flow later:** use a mock BLE bridge in simulator for states and VoiceOver/layout checks. Real CoreBluetooth permissions, discovery, pairing, foreground behavior, service cache and offline transport must be tested on a physical iPad. No watchOS runtime or Android emulator needed. Desktop mocks and iPad Simulator do not talk to each other by default; optional loopback dev bridge is not MVP.

## 3. Build/flash ESP32-S3 firmware — when needed

1. Use the approved [Waveshare ESP32-S3-Touch-AMOLED-2.06](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-2.06). Confirm actual PCB revision, vendor BSP/demo, serial interface and factory recovery method against the [vendor resources](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-2.06/Resources-And-Documents).
2. Install and activate the **pinned** ESP-IDF SDK with the ESP32-S3 Xtensa toolchain and its managed Python environment, CMake/Ninja and flashing tools. Follow [Espressif's guide](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/get-started/index.html) for the corresponding SDK version or the vendor instructions; a latest-version install is not a product pin. E0 evaluates vendor candidates (5.5.5 first, 6.0.2 alternative) and records exact SDK/BSP/LVGL and host matches after builds. Activate the selected version in the terminal (installer activation or that SDK's `export.sh`); every new shell needs it again. Verify `idf.py --version` before compiling. Result on the inspected Mac, 2026-12-15: v5.5.5 with `./install.sh esp32s3` and Python 3.13 installed `xtensa-esp-elf` 14.2.0_20260121, `xtensa-esp-elf-gdb` 17.1_20260402, `openocd-esp32` v0.12.0-esp32-20260424 and `esp-rom-elfs` 20241011 under `~/.espressif/tools`, and `idf.py --version` reported `ESP-IDF v5.5.5`. 5.5.5 bundles neither CMake nor Ninja, so the Homebrew versions from section 1 are the ones in use; a clean ESP32-S3 app built (1074 targets) with only a CMake `CMP0225` author warning. A shallow clone (`--depth 1 --shallow-submodules`) is enough for a pin.
3. Build the vendor LVGL example and isolated BLE HID example before app firmware (done, see [toolchain-handoff.md](toolchain-handoff.md)). The product firmware is `watch/targets/firmware/` (same `src/core`, `src/application`, `src/ui` and generated assets as the simulator). Build it from a clean directory with `IDF_PATH=<ESP-IDF v5.5.5 checkout> watch/tools/firmware/build.sh [BUILD_DIR]`: the script verifies the IDF commit, Python 3.13 and Node 24.14.1, runs `idf.py build` (the target comes from `sdkconfig.defaults`, so no `set-target`), fails if `dependencies.lock` drifts, and packages `padel-watch-fw-v<version>-<sha>/` (binaries, `SHA256SUMS`, `build-info.json`) next to the build dir. CI job `watch_firmware` runs the same script and uploads the package as a 30-day workflow artifact. Commit intended defaults/locks, not generated local config.
4. For device testing, have the watch, a data-capable USB cable, appropriate power, serial access and vendor recovery image/instructions. Find and confirm the actual port (`/dev/cu.*` on macOS, usually `/dev/ttyACM*` or `/dev/ttyUSB*` on Linux); configure Linux serial permissions as needed. Only then flash by following [firmware-flash.md](firmware-flash.md) (checksums, factory backup first, offsets `0x0` / `0x8000` / `0x20000`, recovery) or, from a source build, `idf.py -p <confirmed-port> flash monitor`. Verify chip, offsets and image first. Never erase the whole flash, never program irreversible eFuses on a prototype; the only erase allowed is the `padelcfg` settings partition, by hand.

## 4. Firmware emulator — optional experiment, not needed for MVP

- **Espressif esp-emu:** [upstream releases/instructions](https://github.com/espressif/esp-emulator), [SDK integration guide](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/api-guides/tools/esp-emu.html). Choose supported native host (Apple Silicon macOS or Linux x86_64/arm64) and matching release/tooling; on Intel Mac use desktop SDL or a supported Linux environment. ESP-IDF v5.5.5 has no `idf.py esp-emu` command (none in its `tools/`), so use the standalone flow: download [install.sh](https://raw.githubusercontent.com/espressif/esp-emulator/main/install.sh), run it with `sh` (resolves the latest GitHub release, verifies `SHA256SUMS`, installs one binary at `~/.local/bin/esp-emu`, no sudo), then in an activated ESP-IDF shell run `idf.py build && idf.py merge-bin` and `esp-emu --chip esp32s3 --firmware build/merged-binary.bin`. For scripted runs add `--timeout 10s` or `--exit-on 'main_task: Returned from app_main'`. Start with a minimal ESP32-S3 test image and verify its serial boot: `idf.py create-project --path <new-directory> <name>` (that directory itself becomes the project root, there is no `--target` option and `app_main` is empty), then `idf.py set-target esp32s3 && idf.py build`. Result on the inspected Mac, 2026-12-15: esp-emu 1.5.0 booted a minimal v5.5.5 image from the real ROM through the second-stage bootloader to `app_main` and exited 0 on the `--exit-on` string. BLE in the emulator needs `--elf` plus a virtual controller (`--ble-hci tcp:localhost:9544` with upstream `tools/bumble_test.py`). BLE result on the inspected Mac, 2026-12-15: **PASS** — the v5.5.5 NimBLE `bleprph` example (default config, no encryption or bonding) built for ESP32-S3 and ran in esp-emu 1.5.0 with `--elf build/bleprph.elf --ble-hci tcp:localhost:9544` against upstream `tools/bumble_test.py` (Bumble 0.0.236 in its own venv). The emulator logged `BLE: 8 functions intercepted (ESP32/C3/S3 controller, VHCI)`; the virtual phone scanned, found `nimble-bleprph`, connected, discovered all services, read, wrote (read-back confirmed), subscribed to notifications and disconnected. Not proven by this: the HID-over-GATT profile, pairing or bonding, and any real radio. On macOS there is no path from a physical iPad to the emulated controller; the Linux `hci0` adapter mode is the only physical bridge upstream documents. Virtual BLE is version-/target-dependent; don't assume the complete board BSP, panel, touch, PMIC or iPad connectivity works. Stop or use a minimal emulator-only target if peripherals block boot.
- **Wokwi:** optional GPIO/timer experiment; check the current [ESP32 simulation matrix](https://docs.wokwi.com/guides/esp32) before assuming BLE or board support. No install or subscription required for this plan.

## 5. Physical integration checklist

- Actual approved Waveshare watch and factory recovery path; physical iPad coverage at iPadOS 17.7 and a current supported version with recorded model/OS; conventional Bluetooth keyboard for initial HID tests, using the specified A/Q/B/W mapping and recording the OS keyboard layout; access to Safari, installed PWA and appropriate offline-prepared build.
- For synchronized mode, Xcode device setup, Developer Mode where required, suitable Apple signing/provisioning and permission description for the actual BLE bridge, installed native debug/test build, Bluetooth on both devices. Never log credentials, session codes or personal data.
- Firmware (PBW-122) lab rows, each recorded separately; **all NOT RUN** until a physical result exists. Flash with [firmware-flash.md](firmware-flash.md) and record the artifact `version`/`git_sha`:

  | Row                                                                                                                    | Result  |
  | ---------------------------------------------------------------------------------------------------------------------- | ------- |
  | Boots to the shared UI (`startup`, then `pair` with the stub transport), disarmed, in es-ES / en / pt-BR               | NOT RUN |
  | Display on the 410 × 502 panel matches the screenshots; touch coordinates and multi-finger cancel                      | NOT RUN |
  | Dim, panel-off and wake from a dark panel by touch (first touch swallowed); PMIC power-key wake observation only       | NOT RUN |
  | `E-LCD01`, `E-TP01` fault paths (forced) show `hwfail` / no UI, stay disarmed                                          | NOT RUN |
  | PMIC battery present (percent plausible vs a meter) and absent (`—`)                                                   | NOT RUN |
  | NVS restore after power cycle (language, brightness, timeouts); corrupt `padelcfg` falls back to defaults              | NOT RUN |
  | First boot over the vendor image (foreign data in `padelcfg`): `E-NV01` recovered once, then settings save and restore | NOT RUN |
  | Settings-only reset with `erase_region` of `padelcfg`; reflash keeps settings                                          | NOT RUN |
  | Firmware size, free heap, UI task stack high-water and render latency (NFR-12) measured                                | NOT RUN |
  | Factory backup restore works (`firmware-flash.md` recovery)                                                            | NOT RUN |

- Prepare matching demo match in correct distribution; turn Wi-Fi/data off and keep Bluetooth on. Record separate PASS / FAIL / BLOCKED / NOT RUN for pairing, notification/ACK, reconnect, power/wake, reach, runtime, latency and court tests. Host UI, simulated BLE, native builds and screenshots cannot substitute for physical evidence.
