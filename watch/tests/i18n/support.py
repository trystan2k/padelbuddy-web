"""Shared helpers for the bootstrap generator tests."""

from __future__ import annotations

import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(os.environ.get("PADEL_WATCH_ROOT", Path(__file__).resolve().parents[2]))
PYTHON = os.environ.get("PADEL_PYTHON", sys.executable)
CATALOGS = ROOT / "src" / "ui" / "i18n" / "catalogs"
TOKENS = ROOT / "docs" / "design" / "design-tokens.json"
I18N_TOOL = ROOT / "tools" / "i18n" / "generate_i18n.py"
FONT_TOOL = ROOT / "tools" / "fonts" / "generate_fonts.py"
LOCALES = ("es-ES", "en", "pt-BR")
STARTERS = ROOT / "docs" / "i18n"


def run_tool(tool: Path, *args: str) -> subprocess.CompletedProcess:
    return subprocess.run(
        [PYTHON, str(tool), *args], capture_output=True, text=True, check=False
    )


class TempCatalogs(unittest.TestCase):
    """Each test gets a private copy of the catalogs and an empty output dir."""

    def setUp(self) -> None:
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.tmp = Path(tmp.name)
        self.catalogs = self.tmp / "catalogs"
        shutil.copytree(CATALOGS, self.catalogs)
        self.out = self.tmp / "out"

    def generate(self) -> subprocess.CompletedProcess:
        return run_tool(
            I18N_TOOL, "generate", "--catalogs", str(self.catalogs), "--tokens", str(TOKENS),
            "--out", str(self.out),
        )

    def check(self) -> subprocess.CompletedProcess:
        return run_tool(
            I18N_TOOL, "check", "--catalogs", str(self.catalogs), "--tokens", str(TOKENS),
            "--out", str(self.out),
        )

    def edit(self, locale: str, transform) -> None:
        path = self.catalogs / f"{locale}.json"
        path.write_text(transform(path.read_text(encoding="utf-8")), encoding="utf-8")

    def assertFails(self, result: subprocess.CompletedProcess, needle: str) -> None:
        self.assertNotEqual(result.returncode, 0, result.stdout)
        self.assertIn(needle, result.stderr)
