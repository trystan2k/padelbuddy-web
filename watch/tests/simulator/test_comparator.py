"""Comparator behaviour: benign differences pass, real regressions fail (negative tests)."""

from __future__ import annotations

import importlib.util
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw

ROOT = Path(os.environ["PADEL_WATCH_ROOT"])
SCRIPT = ROOT / "tests/simulator/compare-screenshot.py"
SCREENS = ROOT / "docs/design/screens"
MANIFEST = json.loads((ROOT / "tests/simulator/screens.json").read_text(encoding="utf-8"))

spec = importlib.util.spec_from_file_location("compare_screenshot", SCRIPT)
cmp = importlib.util.module_from_spec(spec)
spec.loader.exec_module(cmp)

REMOTE = SCREENS / "en" / "remote.png"
REGIONS = cmp.parse_regions(MANIFEST["fixtures"]["remote"]["regions"])


def ref() -> Image.Image:
    return cmp.load_rgb(REMOTE)


def shifted(img: Image.Image, dx: int, dy: int) -> Image.Image:
    out = Image.new("RGB", img.size, (0, 0, 0))
    out.paste(img, (dx, dy))
    return out


class Comparator(unittest.TestCase):
    def test_identical_image_passes_with_zero_unmatched(self):
        report = cmp.compare(ref(), ref(), REGIONS)
        self.assertEqual(report["failures"], [])
        self.assertEqual(report["global"], 0)

    def test_one_pixel_shift_is_within_the_edge_tolerance(self):
        report = cmp.compare(shifted(ref(), 1, 1), ref(), REGIONS)
        self.assertEqual(report["failures"], [], report)

    def test_six_pixel_translation_fails(self):
        report = cmp.compare(shifted(ref(), 0, 6), ref(), REGIONS)
        self.assertTrue(report["failures"], report)

    def test_missing_control_fails_its_region(self):
        img = ref()
        draw = ImageDraw.Draw(img)
        draw.rectangle((164, 126, 384, 238), fill=(12, 15, 20))  # team A plus button gone
        report = cmp.compare(img, ref(), REGIONS)
        self.assertTrue(any("cardA" in f for f in report["failures"]), report["failures"])

    def test_wrong_colour_fails(self):
        img = ref()
        px = img.load()
        for y in range(126, 238):
            for x in range(164, 384):
                if px[x, y] == (124, 58, 237):
                    px[x, y] = (180, 83, 9)  # team B amber on team A
        report = cmp.compare(img, ref(), REGIONS)
        self.assertTrue(report["failures"], report)

    def test_extra_element_fails(self):
        img = ref()
        ImageDraw.Draw(img).rectangle((26, 126, 154, 238), fill=(242, 244, 247))
        report = cmp.compare(img, ref(), REGIONS)
        self.assertTrue(report["failures"], report)

    def test_dimension_change_is_a_mismatch(self):
        with self.assertRaises(cmp.Mismatch):
            cmp.compare(ref().crop((0, 0, 410, 500)), ref(), REGIONS)
        with self.assertRaises(cmp.Mismatch):
            cmp.compare(ref().resize((820, 1004)), ref(), REGIONS)

    def test_thresholds_are_not_loosened(self):
        self.assertEqual((cmp.RADIUS, cmp.TOLERANCE, cmp.GLOBAL_MAX, cmp.REGION_MAX), (2, 32, 5.0, 15.0))

    def test_cli_exit_codes_and_failure_artifacts(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            good, bad = tmp / "good.png", tmp / "bad.png"
            ref().save(good)
            shifted(ref(), 0, 8).save(bad)
            regions = json.dumps(MANIFEST["fixtures"]["remote"]["regions"])
            base = [sys.executable, str(SCRIPT), "compare", "--expected", str(REMOTE), "--regions", regions]
            ok = subprocess.run([*base, "--actual", str(good)], capture_output=True, text=True)
            self.assertEqual(ok.returncode, 0, ok.stderr)
            art = tmp / "artifacts"
            fail = subprocess.run([*base, "--actual", str(bad), "--artifacts", str(art), "--name", "x"],
                                  capture_output=True, text=True)
            self.assertEqual(fail.returncode, 1)
            for suffix in ("actual.png", "expected.png", "diff.png", "report.json"):
                self.assertTrue((art / f"x.{suffix}").is_file(), suffix)
            report = json.loads((art / "x.report.json").read_text())
            self.assertTrue(report["failures"] and report["unmatched"]["actual"] > 0)
            size = tmp / "size.png"
            ref().crop((0, 0, 410, 400)).save(size)
            self.assertEqual(subprocess.run([*base, "--actual", str(size)], capture_output=True).returncode, 1)

    def test_regions_only_ignores_the_rest_of_the_frame_but_not_its_regions(self):
        regions = {"status": (0, 0, 410, 48), "strip": (0, 48, 410, 28)}
        other = ref()
        ImageDraw.Draw(other).rectangle((0, 200, 410, 440), fill=(255, 255, 255))  # far outside both regions
        full = cmp.compare(other, ref(), regions)
        self.assertTrue(full["failures"])  # global ceiling trips in full mode
        only = cmp.compare(other, ref(), regions, regions_only=True)
        self.assertEqual(only["failures"], [])
        self.assertEqual(only["mode"], "regions-only")
        broken = ref()
        ImageDraw.Draw(broken).rectangle((0, 0, 410, 40), fill=(255, 0, 255))  # wrecks the status bar
        self.assertTrue(cmp.compare(broken, ref(), regions, regions_only=True)["failures"])
        with self.assertRaises(cmp.Mismatch):
            cmp.compare(ref(), ref(), {}, regions_only=True)  # nothing authored, nothing proven

    def test_regions_only_is_limited_to_the_allow_list(self):
        self.assertEqual(cmp.REGIONS_ONLY_ALLOWED, {"lowbat", "nobattery"})
        with tempfile.TemporaryDirectory() as tmp:
            manifest = json.loads(json.dumps(MANIFEST))
            manifest["fixtures"]["remote"]["mode"] = "regions-only"
            path = Path(tmp) / "screens.json"
            path.write_text(json.dumps(manifest), encoding="utf-8")
            run = subprocess.run(
                [sys.executable, str(SCRIPT), "fixture", "--exe", os.environ["PADEL_SIM_EXE"], "--locale", "en",
                 "--fixture", "remote", "--manifest", str(path), "--screens-dir", str(SCREENS)],
                capture_output=True, text=True)
            self.assertEqual(run.returncode, 2)
            self.assertIn("not allowed", run.stderr)
            manifest["fixtures"]["remote"]["mode"] = "bogus"
            path.write_text(json.dumps(manifest), encoding="utf-8")
            run = subprocess.run(
                [sys.executable, str(SCRIPT), "fixture", "--exe", os.environ["PADEL_SIM_EXE"], "--locale", "en",
                 "--fixture", "remote", "--manifest", str(path), "--screens-dir", str(SCREENS)],
                capture_output=True, text=True)
            self.assertEqual(run.returncode, 2)

    def test_a_dimmed_frame_is_not_the_bright_one(self):
        dimmed = cmp.load_rgb(SCREENS / "en" / "remoteDimmed.png")
        self.assertTrue(cmp.compare(dimmed, ref(), REGIONS)["failures"])

    def test_translation_diff_artifact_marks_mismatch(self):
        report = cmp.compare(shifted(ref(), 0, 6), ref(), REGIONS)
        ua, ub = report["_masks"]
        self.assertTrue(ua and ub)


if __name__ == "__main__":
    unittest.main()
