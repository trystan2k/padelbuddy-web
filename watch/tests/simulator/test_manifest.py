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

# Slice 07 fixtures, explicit. remoteDimmed, dimmed, asleep, settings, mode and sync-only
# screens belong to other slices.
PLAN_FIXTURES = [
    "startup", "hwfail", "pair", "pairing", "paired", "pairfail", "pairtimeout", "verifyPwa",
    "lock", "remoteLocked", "remote", "remoteSent", "remoteBusy", "remoteNotSent", "remoteOff",
    "lost", "reconnect",
]
EXCLUDED = {"remoteDimmed", "dimmed", "asleep", "settings", "mode", "initial", "p1530", "uncertain"}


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
        self.assertEqual(len(PLAN_FIXTURES) * 3, 51)

    def test_locale_to_directory_mapping(self):
        self.assertEqual(MANIFEST["locales"], {"es-ES": "es", "en": "en", "pt-BR": "pt"})

    def test_lock_is_compared_with_remote_locked_artwork(self):
        self.assertEqual(MANIFEST["fixtures"]["lock"]["reference"], "remoteLocked.png")
        self.assertEqual(MANIFEST["fixtures"]["remoteLocked"]["reference"], "remoteLocked.png")
        for name, entry in MANIFEST["fixtures"].items():
            if name != "lock":
                self.assertEqual(entry["reference"], f"{name}.png")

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
