"""Review follow-ups: Python 3.13 preflight, honest README defaults, offline font assets."""

from __future__ import annotations

import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(os.environ["PADEL_WATCH_ROOT"])
BUILD = Path(os.environ["PADEL_BUILD_DIR"])
CMAKE = os.environ["PADEL_CMAKE"]


class PythonPreflight(unittest.TestCase):
    def test_cmake_requires_python_3_13_only(self):
        text = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
        match = re.search(r"find_package\(Python3 ([^ ]+) REQUIRED", text)
        self.assertIsNotNone(match)
        self.assertEqual(match.group(1), "3.13...<3.14")  # hashed Pillow wheels are CPython 3.13 only

    def test_interpreter_used_for_the_build_is_3_13(self):
        out = subprocess.run([os.environ["PADEL_PYTHON"], "-c", "import sys;print(sys.version_info[:2])"],
                             capture_output=True, text=True, check=True).stdout.strip()
        self.assertEqual(out, "(3, 13)")

    def test_pinned_pillow_wheels_are_all_cp313(self):
        text = (ROOT / "tests/simulator/requirements.txt").read_text(encoding="utf-8")
        self.assertIn("CPython 3.13", text)


class ReadmeDefaults(unittest.TestCase):
    def test_auto_accept_is_documented_off_by_default_like_the_code(self):
        readme = (ROOT / "README.md").read_text(encoding="utf-8")
        self.assertNotIn("on by default", readme)
        self.assertIn("off by default", readme)
        header = (ROOT / "targets/simulator/adapters/fake_hid.h").read_text(encoding="utf-8")
        self.assertIn("bool autoAccept = false;", header)


class FontAssetsOffline(unittest.TestCase):
    def run_script(self, dest: Path):
        return subprocess.run(
            [CMAKE, f"-DLOCK={ROOT / 'tools/fonts/fonts.lock.json'}", f"-DDEST={dest}",
             "-DBASE_URL=http://127.0.0.1:9", "-P", str(ROOT / "cmake/font-assets.cmake")],
            capture_output=True, text=True, check=False, timeout=60)

    def populated(self) -> Path:
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        dest = Path(tmp.name) / "fonts"
        shutil.copytree(BUILD / "font-sources", dest)
        return dest

    def test_matching_files_are_reused_with_no_network(self):
        result = self.run_script(self.populated())
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_a_file_with_the_wrong_hash_is_not_trusted(self):
        dest = self.populated()
        with open(dest / "BarlowSemiCondensed-Bold.ttf", "ab") as f:
            f.write(b"\0")
        result = self.run_script(dest)  # must try to download again, which is unreachable here
        self.assertNotEqual(result.returncode, 0)

    def test_a_missing_file_needs_the_network(self):
        dest = self.populated()
        (dest / "OFL.txt").unlink()
        self.assertNotEqual(self.run_script(dest).returncode, 0)


if __name__ == "__main__":
    unittest.main()
