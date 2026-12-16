"""Firmware configuration guards: one version source, portable adapters stay ESP-IDF free."""

from __future__ import annotations

import os
import re
import unittest
from pathlib import Path

ROOT = Path(os.environ["PADEL_WATCH_ROOT"])
ADAPTERS = ROOT / "targets/firmware/main/adapters"

# Files that never include an ESP-IDF header: everything the host tests compile. The ESP
# layer is `esp_*.cpp` next to them.
PORTABLE = [
    "boot_sequence", "battery_monitor", "nvs_settings_store", "panel_power",
    "settings_codec", "touch_router",
]
PORTABLE_HEADERS_ONLY = ["fault_codes.h", "kv_store.h", "ram_bond_store.h", "unavailable_hid_transport.h"]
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
        if firmware.exists():  # arrives with the ESP-IDF project
            text = firmware.read_text(encoding="utf-8")
            self.assertIn("version.cmake", text)
            self.assertIn("PADEL_WATCH_VERSION", text)
            self.assertNotIn(match.group(1), text)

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


if __name__ == "__main__":
    unittest.main()
