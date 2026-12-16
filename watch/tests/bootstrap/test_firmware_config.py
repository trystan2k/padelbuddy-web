"""Firmware configuration guards: one version source, portable adapters stay ESP-IDF free."""

from __future__ import annotations

import os
import re
import unittest
from pathlib import Path

ROOT = Path(os.environ["PADEL_WATCH_ROOT"])
FIRMWARE = ROOT / "targets/firmware"
ADAPTERS = FIRMWARE / "main/adapters"

# Files that never include an ESP-IDF header: everything the host tests compile. The ESP
# layer is `esp_*.cpp` next to them.
PORTABLE = [
    "boot_sequence", "battery_monitor", "nvs_settings_store", "panel_power",
    "settings_codec", "touch_router", "ble_hid_transport", "peer_id",
]
PORTABLE_HEADERS_ONLY = ["fault_codes.h", "kv_store.h", "ram_bond_store.h", "unavailable_hid_transport.h",
                         "ble_hid_driver.h", "driver_bond_store.h", "keyboard_report_map.h",
                         "ccc_decode.h"]
FORBIDDEN_INCLUDE = re.compile(r'#\s*include\s*[<"](esp_[^>"]*|nvs[^>"]*|freertos/[^>"]*|driver/[^>"]*|bsp/[^>"]*)[>"]')


class FirmwareConfig(unittest.TestCase):
    def test_version_single_source(self):
        version = (ROOT / "cmake/version.cmake").read_text(encoding="utf-8")
        match = re.search(r"set\(PADEL_WATCH_VERSION (\d+\.\d+\.\d+)\)", version)
        self.assertIsNotNone(match, "version.cmake must define PADEL_WATCH_VERSION")

        host = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertLess(host.index("include(cmake/version.cmake)"), host.index("project(padel_watch"))
        self.assertIn("project(padel_watch VERSION ${PADEL_WATCH_VERSION}", host)

        # No second literal of the version anywhere in the CMake build.
        for path in [ROOT / "CMakeLists.txt", ROOT / "targets/simulator/CMakeLists.txt",
                     ROOT / "cmake/shared-ui.cmake"]:
            self.assertNotIn(match.group(1), path.read_text(encoding="utf-8"), path.name)

        firmware = ROOT / "targets/firmware/CMakeLists.txt"
        self.assertTrue(firmware.is_file(), "the ESP-IDF project must exist")
        text = firmware.read_text(encoding="utf-8")
        self.assertIn("version.cmake", text)
        self.assertRegex(text, r'set\(PROJECT_VER "\$\{PADEL_WATCH_VERSION\}"\)')
        self.assertNotIn(match.group(1), text)
        # The shared component takes the About version from the same variable.
        shared = (ROOT / "targets/firmware/components/padel_shared/CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn('PADEL_WATCH_VERSION="${PADEL_WATCH_VERSION}"', shared)
        self.assertNotIn(match.group(1), shared)

    def test_portable_adapters_have_no_idf_includes(self):
        files = [ADAPTERS / f"{name}.{ext}" for name in PORTABLE for ext in ("h", "cpp")]
        files += [ADAPTERS / name for name in PORTABLE_HEADERS_ONLY]
        for path in files:
            self.assertTrue(path.is_file(), path.name)
            for line in path.read_text(encoding="utf-8").splitlines():
                self.assertIsNone(FORBIDDEN_INCLUDE.search(line), f"{path.name}: {line}")

    def test_pmic_reader_interface_has_no_write(self):
        text = (ADAPTERS / "battery_monitor.h").read_text(encoding="utf-8")
        self.assertNotRegex(text, r"\b(write|writeRegister|setRegister)\w*\s*\(")


def kconfig(path: Path) -> dict:
    """CONFIG_X=value pairs of a defaults file ("# CONFIG_X is not set" gives "n")."""
    values = {}
    for line in path.read_text(encoding="utf-8").splitlines():
        line = line.strip()
        match = re.match(r"CONFIG_(\w+)=(.*)$", line) or None
        if match:
            values[match.group(1)] = match.group(2).strip('"')
            continue
        unset = re.match(r"# CONFIG_(\w+) is not set$", line)
        if unset:
            values[unset.group(1)] = "n"
    return values


def partitions(path: Path) -> list:
    rows = []
    for line in path.read_text(encoding="utf-8").splitlines():
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        cells = [c.strip() for c in line.split(",")]
        rows.append({"name": cells[0], "type": cells[1], "subtype": cells[2],
                     "offset": int(cells[3], 0), "size": int(cells[4], 0)})
    return rows


def firmware_sources() -> list:
    files = [p for p in FIRMWARE.rglob("*") if p.suffix in {".cpp", ".h", ".c", ".txt", ".yml", ".csv", ".sh"}]
    return [p for p in files if "managed_components" not in p.parts and "build" not in p.parts]


class FirmwareProject(unittest.TestCase):
    def test_lvgl_kconfig_matches_simulator_lv_conf(self):
        conf = (ROOT / "targets/simulator/lv_conf.h").read_text(encoding="utf-8")
        defaults = kconfig(FIRMWARE / "sdkconfig.defaults")
        # Options the shared UI relies on; the rest differs on purpose (see sdkconfig.defaults).
        for option in ("LV_USE_DRAW_SW", "LV_USE_LINE", "LV_FONT_MONTSERRAT_14",
                       "LV_USE_ASSERT_NULL", "LV_USE_ASSERT_MALLOC"):
            self.assertRegex(conf, rf"#define {option} 1\b", f"simulator lv_conf.h {option}")
            self.assertEqual(defaults.get(option), "y", f"sdkconfig.defaults {option}")
        self.assertIn("#define LV_FONT_DEFAULT &lv_font_montserrat_14", conf)
        self.assertEqual(defaults.get("LV_FONT_DEFAULT_MONTSERRAT_14"), "y")
        # The panel is RGB565; the host renders 32 bit.
        self.assertEqual(defaults.get("LV_COLOR_DEPTH_16"), "y")

    def test_build_flags_keep_errors_and_forbid_exceptions(self):
        defaults = kconfig(FIRMWARE / "sdkconfig.defaults")
        self.assertEqual(defaults.get("IDF_TARGET"), "esp32s3")
        self.assertEqual(defaults.get("COMPILER_CXX_EXCEPTIONS"), "n")
        self.assertEqual(defaults.get("COMPILER_DISABLE_DEFAULT_ERRORS"), "n")
        for path in (FIRMWARE / "main/CMakeLists.txt", FIRMWARE / "components/padel_shared/CMakeLists.txt"):
            self.assertIn("-Wall -Wextra -Werror", path.read_text(encoding="utf-8"), path.name)
        for path in firmware_sources():
            if path.suffix in {".txt", ".cpp", ".h"}:
                text = path.read_text(encoding="utf-8")
                self.assertNotRegex(text, r"-Wno-error|-Wno-(?:all|extra)", path.name)

    def test_settings_partition_exists_and_layout_fits(self):
        rows = partitions(FIRMWARE / "partitions.csv")
        by_name = {r["name"]: r for r in rows}
        self.assertEqual(by_name["padelcfg"]["type"], "data")
        self.assertEqual(by_name["padelcfg"]["subtype"], "nvs")
        self.assertGreaterEqual(by_name["padelcfg"]["size"], 0x3000)  # at least 3 NVS pages
        self.assertIn("nvs", by_name)  # the default partition stays for the BLE stack
        self.assertEqual(by_name["factory"]["offset"] % 0x10000, 0)  # app alignment
        defaults = kconfig(FIRMWARE / "sdkconfig.defaults")
        flash = {"32MB": 32 << 20, "16MB": 16 << 20}[
            next(k for k in ("32MB", "16MB") if defaults.get(f"ESPTOOLPY_FLASHSIZE_{k}") == "y")]
        ordered = sorted(rows, key=lambda r: r["offset"])
        self.assertGreaterEqual(ordered[0]["offset"], 0x9000)  # after bootloader and table
        for a, b in zip(ordered, ordered[1:]):
            self.assertLessEqual(a["offset"] + a["size"], b["offset"], f"{a['name']} overlaps {b['name']}")
        self.assertLessEqual(ordered[-1]["offset"] + ordered[-1]["size"], flash)
        self.assertEqual(defaults.get("PARTITION_TABLE_CUSTOM_FILENAME"), "partitions.csv")

    def test_only_one_file_touches_nvs(self):
        # The `nvs_*` API and headers; the portable `nvs_settings_store` file name is not the API.
        api = re.compile(r"\bnvs(?:_(?!settings_store\b)\w+|\.h\b)|\bnvs_flash\b")
        offenders = []
        for path in firmware_sources():
            if path.suffix in {".cpp", ".h", ".c"} and api.search(path.read_text(encoding="utf-8")):
                offenders.append(path.name)
        # The BLE stack keeps its bonds in the default partition: one file starts it, never erases it.
        self.assertEqual(sorted(offenders), ["esp_ble_hid_driver.cpp", "esp_kv_store.cpp"])

    def test_ble_driver_never_erases_and_keeps_bonds_out_of_settings(self):
        text = (ADAPTERS / "esp_ble_hid_driver.cpp").read_text(encoding="utf-8")
        self.assertRegex(text, r"\bnvs_flash_init\s*\(\s*\)")             # the stack's default partition
        self.assertNotRegex(text, r"\bnvs_flash_erase\w*\s*\(")
        self.assertNotRegex(text, r"\bnvs_(?:open|erase_all|set|get)\w*\s*\(")
        self.assertNotIn("padelcfg", text)
        self.assertNotRegex(text, r"esp_ble_gap_clear_bond|clear_bond_device")  # forget removes one bond
        # Never log an address, key or passkey.
        for line in text.splitlines():
            if "ESP_LOG" in line:
                self.assertNotRegex(line, r"(?i)addr|passkey|key\b|peer|bda", line)

    def test_bluetooth_kconfig(self):
        defaults = kconfig(FIRMWARE / "sdkconfig.defaults")
        self.assertEqual(defaults.get("BT_ENABLED"), "y")
        self.assertEqual(defaults.get("BT_BLUEDROID_ENABLED"), "y")
        self.assertEqual(defaults.get("BT_CLASSIC_ENABLED"), "n")
        self.assertEqual(defaults.get("BT_BLE_SMP_ENABLE"), "y")
        # esp_hidd advertises through the legacy APIs; BLE 5 extended features stay off.
        self.assertEqual(defaults.get("BT_BLE_42_FEATURES_SUPPORTED"), "y")
        self.assertEqual(defaults.get("BT_BLE_50_FEATURES_SUPPORTED"), "n")

    def test_pairing_security_mode_is_documented(self):
        # IO capability none is Just Works: no first-pairing MITM protection must be stated.
        driver = (ADAPTERS / "esp_ble_hid_driver.cpp").read_text(encoding="utf-8")
        self.assertIn("ESP_IO_CAP_NONE", driver)
        self.assertIn("ESP_LE_AUTH_REQ_SC_BOND", driver)
        for name in ("docs/firmware-flash.md", "docs/toolchain-handoff.md"):
            text = (ROOT / name).read_text(encoding="utf-8")
            self.assertIn("Just Works", text, name)
            self.assertRegex(text, r"(?i)man-in-the-middle", name)

    def test_nvs_use_is_limited_to_the_settings_partition(self):
        text = (ADAPTERS / "esp_kv_store.cpp").read_text(encoding="utf-8")
        self.assertNotRegex(text, r"\bnvs_flash_init\s*\(")        # default partition
        self.assertNotRegex(text, r"\bnvs_flash_erase\s*\(")       # whole default partition
        self.assertNotRegex(text, r"\bnvs_open\s*\(")              # default partition
        self.assertNotRegex(text, r"\bnvs_erase_all\s*\(")
        self.assertIn("nvs_flash_erase_partition(label_)", text)
        self.assertIn("nvs_flash_init_partition(label_)", text)
        root = (FIRMWARE / "main/app_main.cpp").read_text(encoding="utf-8")
        self.assertIn('kSettingsPartition = "padelcfg"', root)

    def test_no_sleep_and_no_whole_flash_erase(self):
        forbidden = re.compile(
            r"esp_deep_sleep|esp_light_sleep|esp_sleep_|erase_flash|esp_flash_erase_chip|"
            r"esp_partition_erase_range|nvs_flash_erase\s*\(")
        for path in firmware_sources() + [ROOT / "tools/firmware/build.sh"]:
            self.assertIsNone(forbidden.search(path.read_text(encoding="utf-8")), path.name)

    def test_ci_and_docs_never_erase_the_whole_flash(self):
        # Prose may say "never run erase_flash"; no command in a code fence or workflow may.
        command = re.compile(r"(esptool\S*|idf\.py)\b.*\berase[-_]flash\b")
        for path in [ROOT / "../.github/workflows/ci.yml", ROOT / "docs/firmware-flash.md",
                     ROOT / "docs/simulator-setup.md", ROOT / "tools/firmware/package.py"]:
            for line in path.read_text(encoding="utf-8").splitlines():
                self.assertIsNone(command.search(line), f"{path.name}: {line}")

    def test_package_idf_pin_matches_build_script(self):
        package = (ROOT / "tools/firmware/package.py").read_text(encoding="utf-8")
        build = (ROOT / "tools/firmware/build.sh").read_text(encoding="utf-8")
        ci = (ROOT / "../.github/workflows/ci.yml").read_text(encoding="utf-8")
        tag = re.search(r'IDF_TAG = "([^"]+)"', package).group(1)
        commit = re.search(r'IDF_COMMIT = "([0-9a-f]{40})"', package).group(1)
        self.assertIn(f'IDF_TAG="{tag}"; IDF_COMMIT="{commit}"', build)
        self.assertIn(f"IDF_TAG: {tag}", ci)
        self.assertIn(f"IDF_COMMIT: {commit}", ci)

    def test_no_score_or_ack_identifiers_in_firmware(self):
        # Scoring stays in the React app; firmware adapters know nothing of it.
        words = re.compile(r"\b(score|scoring|ack|acknowledg\w*|point[A-Z]?\w*Count|winner)\b", re.IGNORECASE)
        for path in firmware_sources():
            if path.suffix not in {".cpp", ".h"}:
                continue
            for line in path.read_text(encoding="utf-8").splitlines():
                code = line.split("//")[0]
                self.assertIsNone(words.search(code), f"{path.name}: {line}")

    def test_pmic_glue_is_read_only(self):
        text = (ADAPTERS / "esp_pmic_reader.cpp").read_text(encoding="utf-8")
        self.assertRegex(text, r"i2c_master_transmit_receive\(")
        self.assertNotRegex(text, r"i2c_master_transmit\s*\(")
        self.assertNotRegex(text, r"\bwriteRegister|\bsetRegister")

    def test_build_script_pins_match_toolchain_smoke(self):
        build = (ROOT / "tools/firmware/build.sh").read_text(encoding="utf-8")
        smoke = (ROOT / "tools/toolchain-smoke/run.sh").read_text(encoding="utf-8")
        for name in ("IDF_TAG", "IDF_COMMIT", "HOST_NODE"):
            self.assertEqual(re.search(rf'{name}="([^"]+)"', build).group(1),
                             re.search(rf'{name}="([^"]+)"', smoke).group(1), name)
        self.assertIn("dependencies.lock", build)
        self.assertNotRegex(build, r"set-target")  # the target comes from sdkconfig.defaults


if __name__ == "__main__":
    unittest.main()
