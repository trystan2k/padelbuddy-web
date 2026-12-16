"""The converter install is reused only while it matches the checked-in package files."""

from __future__ import annotations

import hashlib
import importlib.util
import json
import shutil
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

from support import ROOT

spec = importlib.util.spec_from_file_location("generate_fonts", ROOT / "tools/fonts/generate_fonts.py")
gf = importlib.util.module_from_spec(spec)
sys.modules["generate_fonts"] = gf
spec.loader.exec_module(gf)


class EnsureConverter(unittest.TestCase):
    def setUp(self) -> None:
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.tmp = Path(tmp.name)
        self.here = self.tmp / "tools"
        self.here.mkdir()
        for name in ("package.json", "package-lock.json"):
            shutil.copyfile(ROOT / "tools/fonts" / name, self.here / name)
        self.work = self.tmp / "work"
        self.node = self.tmp / "bin" / "node"
        self.installs = 0
        patcher = mock.patch.object(gf, "HERE", self.here)
        patcher.start()
        self.addCleanup(patcher.stop)
        run = mock.patch.object(gf.subprocess, "run", side_effect=self.fake_npm)
        self.run = run.start()
        self.addCleanup(run.stop)

    def fake_npm(self, cmd, cwd=None, env=None, check=False, **kw):
        """Stand-in for `npm ci`: lay out node_modules like the real one."""
        self.installs += 1
        pkg = Path(cwd) / "node_modules" / "lv_font_conv"
        pkg.mkdir(parents=True, exist_ok=True)
        (pkg / "lv_font_conv.js").write_text("// converter\n")
        (pkg / "package.json").write_text(json.dumps({"version": "1.5.3"}))

    def ensure(self) -> Path:
        return gf.ensure_converter(self.work, self.node, "1.5.3")

    def test_first_use_installs(self):
        self.assertTrue(self.ensure().is_file())
        self.assertEqual(self.installs, 1)

    def test_unchanged_package_files_reuse_the_install(self):
        self.ensure()
        self.ensure()
        self.assertEqual(self.installs, 1)

    def test_changed_lockfile_reinstalls(self):
        self.ensure()
        lock = self.here / "package-lock.json"
        lock.write_text(lock.read_text() + "\n")
        self.ensure()
        self.assertEqual(self.installs, 2)
        self.ensure()
        self.assertEqual(self.installs, 2)

    def test_changed_package_json_reinstalls(self):
        self.ensure()
        pkg = self.here / "package.json"
        pkg.write_text(pkg.read_text().replace("1.5.3", "1.5.4"))
        self.ensure()
        self.assertEqual(self.installs, 2)

    def test_install_without_a_stamp_is_not_trusted(self):
        # An existing converter of unknown origin (older build tree) is reinstalled once.
        pkg = self.work / "lv_font_conv" / "node_modules" / "lv_font_conv"
        pkg.mkdir(parents=True)
        (pkg / "lv_font_conv.js").write_text("// stale\n")
        self.ensure()
        self.assertEqual(self.installs, 1)

    def test_stale_modules_are_removed_before_reinstall(self):
        self.ensure()
        leftover = self.work / "lv_font_conv" / "node_modules" / "old-package"
        leftover.mkdir()
        (self.here / "package-lock.json").write_text("{}\n")
        self.ensure()
        self.assertFalse(leftover.exists())


if __name__ == "__main__":
    unittest.main()
