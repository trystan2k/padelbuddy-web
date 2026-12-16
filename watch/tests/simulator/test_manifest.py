"""Manifest completeness, directory mapping, native resolution and pinned policy."""

from __future__ import annotations

import importlib.util
import json
import os
import subprocess
import unittest
from pathlib import Path

from PIL import Image

ROOT = Path(os.environ["PADEL_WATCH_ROOT"])
SCREENS = ROOT / "docs/design/screens"
MANIFEST = json.loads((ROOT / "tests/simulator/screens.json").read_text(encoding="utf-8"))
SIM = os.environ["PADEL_SIM_EXE"]

# Slice 07, 08 and 10 fixtures, explicit. Connection and sync-only screens belong to other
# slices (the HID-only Control mode page, modeHidOnly, is in); settingsAuto is a sync/Automatic state a HID-only build can't reach (PBW-132).
PLAN_FIXTURES = [
    "startup", "hwfail", "pair", "pairing", "paired", "pairfail", "pairtimeout", "verifyPwa",
    "lock", "remoteLocked", "remote", "remoteSent", "remoteBusy", "remoteNotSent", "remoteOff",
    "lost", "reconnect",
    "remoteDimmed", "dimmed", "asleep", "settingsRemote", "settings", "language", "brightness",
    "dimBrightness", "dimTimeout", "sleepTimeout", "settingsSaveErr", "about", "lowbat", "nobattery",
    "modeHidOnly",
]
EXCLUDED = {"settingsAuto", "mode", "initial", "p1530", "uncertain"}
REFERENCE_OVERRIDES = {
    "lock": "remoteLocked.png",
    "dimmed": "remoteDimmed.png",
    "settings": "settingsRemote.png",
}
REGIONS_ONLY = {"lowbat", "nobattery"}


def comparator():
    spec = importlib.util.spec_from_file_location("compare_screenshot", ROOT / "tests/simulator/compare-screenshot.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class Manifest(unittest.TestCase):
    def test_fixture_manifest_is_exactly_the_plan_and_the_simulator_list(self):
        self.assertEqual(list(MANIFEST["fixtures"]), PLAN_FIXTURES)
        listed = subprocess.run([SIM, "--list-fixtures"], capture_output=True, text=True, check=True).stdout.split()
        self.assertEqual(listed, PLAN_FIXTURES)
        self.assertFalse(EXCLUDED & set(MANIFEST["fixtures"]))
        self.assertEqual(len(PLAN_FIXTURES) * 3, 96)

    def test_locale_to_directory_mapping(self):
        self.assertEqual(MANIFEST["locales"], {"es-ES": "es", "en": "en", "pt-BR": "pt"})

    def test_reference_overrides_are_exactly_the_decided_ones(self):
        for name, entry in MANIFEST["fixtures"].items():
            self.assertEqual(entry["reference"], REFERENCE_OVERRIDES.get(name, f"{name}.png"), name)
        # dimmed.png is a synchronized asset: no HID fixture may compare against it.
        self.assertNotIn("dimmed.png", {e["reference"] for e in MANIFEST["fixtures"].values()})

    def test_regions_only_mode_is_for_lowbat_and_nobattery_status_and_strip(self):
        for name, entry in MANIFEST["fixtures"].items():
            self.assertEqual(entry.get("mode") == "regions-only", name in REGIONS_ONLY, name)
        status = [0, 0, 410, 48]
        strip = [0, 48, 410, 28]
        # lowbat's reference strip is a toast the HID build also shows; nobattery's is sync match
        # content, so its strip comparison is deferred to the sync slice (owner decision).
        self.assertEqual(MANIFEST["fixtures"]["lowbat"]["regions"], {"status": status, "strip": strip})
        self.assertEqual(MANIFEST["fixtures"]["nobattery"]["regions"], {"status": status})

    def test_every_reference_exists_at_native_resolution_without_resize(self):
        for folder in MANIFEST["locales"].values():
            for name, entry in MANIFEST["fixtures"].items():
                path = SCREENS / folder / entry["reference"]
                self.assertTrue(path.is_file(), path)
                with Image.open(path) as img:
                    self.assertEqual(img.size, (410, 502), f"{folder}/{name}")

    def test_regions_are_authored_and_inside_the_screen(self):
        for name, entry in MANIFEST["fixtures"].items():
            self.assertTrue(entry["regions"], name)
            for region, (x, y, w, h) in entry["regions"].items():
                self.assertTrue(x >= 0 and y >= 0 and w > 0 and h > 0 and x + w <= 410 and y + h <= 502, f"{name}.{region}")

    def test_policy_is_the_plan_ceiling_and_matches_the_comparator(self):
        policy = MANIFEST["policy"]
        self.assertEqual(policy, {"radius": 2, "tolerance": 32, "globalMaxPercent": 5.0, "regionMaxPercent": 15.0})
        module = comparator()
        self.assertEqual((module.RADIUS, module.TOLERANCE, module.GLOBAL_MAX, module.REGION_MAX), (2, 32, 5.0, 15.0))


if __name__ == "__main__":
    unittest.main()
