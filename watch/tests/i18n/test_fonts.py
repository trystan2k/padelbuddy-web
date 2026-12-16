"""Font generation: pinned inputs, determinism across clean dirs, altered/stale assets."""

from __future__ import annotations

import hashlib
import os
import shutil
import tempfile
import unittest
from pathlib import Path

from support import CATALOGS, FONT_TOOL, ROOT, TOKENS, run_tool

BUILD = os.environ.get("PADEL_BUILD_DIR")


def digest(directory: Path) -> dict[str, str]:
    return {p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in sorted(directory.iterdir())}


@unittest.skipUnless(BUILD, "PADEL_BUILD_DIR is set by CTest")
class Fonts(unittest.TestCase):
    def setUp(self) -> None:
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.tmp = Path(tmp.name)
        self.font_dir = Path(BUILD) / "font-sources"
        self.work = Path(BUILD) / "font-tools"  # cached converter install

    def generate(self, out: Path, catalogs: Path = CATALOGS):
        return run_tool(
            FONT_TOOL, "generate", "--tokens", str(TOKENS), "--catalogs", str(catalogs),
            "--font-dir", str(self.font_dir), "--out", str(out), "--work", str(self.work),
        )

    def check(self, out: Path, catalogs: Path = CATALOGS):
        return run_tool(
            FONT_TOOL, "check", "--tokens", str(TOKENS), "--catalogs", str(catalogs),
            "--font-dir", str(self.font_dir), "--out", str(out),
        )

    def test_clean_dirs_generate_identical_assets(self):
        a, b = self.tmp / "a", self.tmp / "b"
        for out in (a, b):
            result = self.generate(out)
            self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(digest(a), digest(b))
        self.assertEqual(self.check(a).returncode, 0)

    def test_build_tree_assets_match_clean_generation(self):
        fresh = self.tmp / "fresh"
        self.assertEqual(self.generate(fresh).returncode, 0)
        built = digest(Path(BUILD) / "generated")
        fresh_digest = digest(fresh)
        self.assertEqual(fresh_digest, {n: built[n] for n in fresh_digest}, "build assets differ")

    def test_only_hid_styles_and_no_score_font(self):
        out = self.tmp / "out"
        self.generate(out)
        names = sorted(p.name for p in out.glob("pb_font_*.c"))
        self.assertEqual(
            names,
            sorted(f"pb_font_{s}.c" for s in
                   ("title", "team", "body", "buttonLg", "button", "status", "strip", "micro", "chip")),
        )

    def test_altered_font_fails_check(self):
        out = self.tmp / "out"
        self.generate(out)
        path = out / "pb_font_body.c"
        path.write_text(path.read_text(encoding="utf-8") + "\n/* x */\n", encoding="utf-8")
        result = self.check(out)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("pb_font_body.c altered", result.stderr)

    def test_stale_font_after_catalog_edit_fails_check(self):
        out = self.tmp / "out"
        self.generate(out)
        catalogs = self.tmp / "catalogs"
        shutil.copytree(CATALOGS, catalogs)
        en = catalogs / "en.json"
        en.write_text(en.read_text(encoding="utf-8").replace('"Team A"', '"Squad A"'), encoding="utf-8")
        result = self.check(out, catalogs)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("stale", result.stderr)

    def test_tampered_font_asset_is_rejected(self):
        bad = self.tmp / "fonts"
        shutil.copytree(self.font_dir, bad)
        with open(bad / "BarlowSemiCondensed-Bold.ttf", "ab") as f:
            f.write(b"\0")
        result = run_tool(
            FONT_TOOL, "check", "--tokens", str(TOKENS), "--catalogs", str(CATALOGS),
            "--font-dir", str(bad), "--out", str(self.tmp / "none"),
        )
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("sha256", result.stderr)

    def test_license_is_shipped(self):
        self.assertTrue((ROOT / "tools/fonts/OFL-BarlowSemiCondensed.txt").is_file())


if __name__ == "__main__":
    unittest.main()
