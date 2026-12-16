"""Pin and asset presence: pinned sources, font hashes, toolchain handoff consistency."""

from __future__ import annotations

import hashlib
import json
import os
import re
import subprocess
import unittest
from pathlib import Path

ROOT = Path(os.environ["PADEL_WATCH_ROOT"])
BUILD = Path(os.environ["PADEL_BUILD_DIR"])
SYSTEM_SDL2 = os.environ.get("PADEL_SYSTEM_SDL2") == "ON"

DEPS = (ROOT / "cmake/host-dependencies.cmake").read_text(encoding="utf-8")
LOCK = json.loads((ROOT / "tools/fonts/fonts.lock.json").read_text(encoding="utf-8"))
SMOKE = (ROOT / "tools/toolchain-smoke/run.sh").read_text(encoding="utf-8")


def cmake_var(name: str) -> str:
    return re.search(rf"set\({name} (\S+)\)", DEPS).group(1)


def git_head(path: Path) -> str:
    return subprocess.run(
        ["git", "-C", str(path), "rev-parse", "HEAD"], capture_output=True, text=True, check=True
    ).stdout.strip()


class Pins(unittest.TestCase):
    def test_lvgl_pin_matches_toolchain_handoff_and_fetched_source(self):
        commit = cmake_var("PADEL_LVGL_COMMIT")
        self.assertEqual(commit, "85aa60d18b3d5e5588d7b247abf90198f07c8a63")
        self.assertIn(f'LVGL_COMMIT="{commit}"', SMOKE)
        self.assertEqual(git_head(BUILD / "_deps/lvgl-src"), commit)

    def test_sdl2_pin(self):
        commit = cmake_var("PADEL_SDL2_COMMIT")
        self.assertEqual(commit, "5d249570393f7a37e037abf22cd6012a4cc56a71")
        self.assertEqual(cmake_var("PADEL_SDL2_TAG"), "release-2.32.10")
        if SYSTEM_SDL2:
            self.assertIn("find_package(SDL2 CONFIG REQUIRED)", DEPS)
        else:
            self.assertEqual(git_head(BUILD / "_deps/sdl2-src"), commit)

    def test_never_silent_sdl3_fallback(self):
        self.assertNotIn("SDL3", DEPS.replace("SDL3 or", ""))

    def test_reference_port_is_recorded_not_built(self):
        self.assertIn("618e9c78dbbf48f5a4e0e3039bd43644e18f037e", DEPS)
        self.assertNotIn("lv_port_pc_vscode.git", DEPS)

    def test_font_pins_and_converter_match_handoff(self):
        self.assertEqual(LOCK["source"]["revision"], "99c71a05dd6b9e1224bd42d3ecef52ad91f72f65")
        self.assertEqual(LOCK["lv_font_conv"], "1.5.3")
        self.assertIn(f'LV_FONT_CONV="{LOCK["lv_font_conv"]}"', SMOKE)
        self.assertEqual(LOCK["node"], "24.14.1")
        lockfile = json.loads((ROOT / "tools/fonts/package-lock.json").read_text(encoding="utf-8"))
        self.assertEqual(lockfile["packages"]["node_modules/lv_font_conv"]["version"], "1.5.3")

    def test_font_files_present_with_pinned_hashes(self):
        self.assertEqual(
            sorted(LOCK["files"]),
            sorted(["BarlowSemiCondensed-Medium.ttf", "BarlowSemiCondensed-SemiBold.ttf",
                    "BarlowSemiCondensed-Bold.ttf", "OFL.txt"]),
        )
        for name, want in LOCK["files"].items():
            data = (BUILD / "font-sources" / name).read_bytes()
            self.assertEqual(hashlib.sha256(data).hexdigest(), want, name)
        ofl = (ROOT / "tools/fonts/OFL-BarlowSemiCondensed.txt").read_bytes()
        self.assertEqual(hashlib.sha256(ofl).hexdigest(), LOCK["files"]["OFL.txt"])

    def test_generated_assets_present(self):
        gen = BUILD / "generated"
        for name in ("i18n_catalog.gen.h", "i18n_catalog.gen.cpp", "design_tokens.gen.h",
                     "fonts.gen.h", "fonts.gen.cpp", "fonts.manifest.json"):
            self.assertTrue((gen / name).is_file(), name)
        self.assertEqual(len(list(gen.glob("pb_font_*.c"))), 9)

    def test_simulator_executable_location(self):
        self.assertTrue((BUILD / "bin" / "padel-watch-sim").is_file())

    def test_no_upstream_trees_checked_in(self):
        tracked = subprocess.run(
            ["git", "-C", str(ROOT), "ls-files", "--others", "--cached", "--exclude-standard", "."],
            capture_output=True, text=True, check=True,
        ).stdout.splitlines()
        offenders = [f for f in tracked if f.startswith(("build/", "lvgl/", "SDL"))]
        self.assertEqual(offenders[:5], [], "upstream or build trees are not ignored")


def lock_versions(path: Path) -> dict:
    """name -> version of every locked component (entry level only, not nested requirements)."""
    versions, name = {}, None
    in_deps = False
    for line in path.read_text(encoding="utf-8").splitlines():
        if line == "dependencies:":
            in_deps = True
        elif not line.startswith(" "):
            in_deps = False
        if not in_deps:
            continue
        entry = re.match(r"^  ([\w./-]+):$", line)
        if entry:
            name = entry.group(1)
        version = re.match(r"^    version: '?([^'\s]+)'?$", line)
        if version and name:
            versions[name] = version.group(1)
    return versions


class FirmwareLock(unittest.TestCase):
    """Firmware pins: idf_component.yml, its dependencies.lock, the vendor demo lock and the handoff."""

    PINS = {
        "waveshare/esp32_s3_touch_amoled_2_06": "2.0.1",
        "lvgl/lvgl": "9.5.0",
        "espressif/esp_lvgl_port": "2.9.3",
    }

    def test_manifest_pins_are_exact_and_match_the_handoff(self):
        manifest = (ROOT / "targets/firmware/main/idf_component.yml").read_text(encoding="utf-8")
        handoff = (ROOT / "docs/toolchain-handoff.md").read_text(encoding="utf-8")
        for name, version in self.PINS.items():
            self.assertRegex(manifest, rf'''{re.escape(name)}: ["']{re.escape(version)}["']''')
        self.assertRegex(manifest, r'''idf: ["']5\.5\.5["']''')
        self.assertIn("`waveshare/esp32_s3_touch_amoled_2_06` 2.0.1", handoff)
        self.assertIn("`lvgl/lvgl` **9.5.0**", handoff)
        self.assertIn("`espressif/esp_lvgl_port` 2.9.3", handoff)

    def test_firmware_lock_resolves_the_manifest_pins(self):
        lock = lock_versions(ROOT / "targets/firmware/dependencies.lock")
        for name, version in self.PINS.items():
            self.assertEqual(lock.get(name), version, name)
        self.assertEqual(lock.get("idf"), "5.5.5")
        text = (ROOT / "targets/firmware/dependencies.lock").read_text(encoding="utf-8")
        self.assertRegex(text, r"(?m)^target: esp32s3$")

    def test_firmware_lock_agrees_with_the_vendor_demo_lock(self):
        # Same board support, same LVGL and port as the toolchain smoke proved.
        vendor = lock_versions(ROOT / "tools/toolchain-smoke/vendor-lvgl-demo.dependencies.lock")
        lock = lock_versions(ROOT / "targets/firmware/dependencies.lock")
        for name in (*self.PINS, "waveshare/esp_lcd_sh8601", "espressif/esp_lcd_touch",
                     "espressif/esp_lcd_touch_ft5x06", "espressif/esp_lcd_touch_cst816s"):
            self.assertEqual(lock.get(name), vendor.get(name), name)


if __name__ == "__main__":
    unittest.main()
