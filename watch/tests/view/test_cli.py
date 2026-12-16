"""Simulator CLI: --locale, --fixture, --capture, headless via SDL_VIDEODRIVER=dummy."""

from __future__ import annotations

import os
import struct
import subprocess
import tempfile
import unittest
import zlib
from pathlib import Path

EXE = os.environ["PADEL_SIM_EXE"]
ENV = dict(os.environ, SDL_VIDEODRIVER="dummy")

EXPECTED_FIXTURES = [
    "startup", "hwfail", "pair", "pairing", "paired", "pairfail", "pairtimeout", "verifyPwa",
    "lock", "remoteLocked", "remote", "remoteSent", "remoteBusy", "remoteNotSent", "remoteOff",
    "lost", "reconnect",
    "remoteDimmed", "dimmed", "asleep", "settingsRemote", "settings", "language", "brightness",
    "dimBrightness", "dimTimeout", "sleepTimeout", "settingsSaveErr", "about", "lowbat", "nobattery",
    "modeHidOnly",
]


def run(*args: str) -> subprocess.CompletedProcess:
    return subprocess.run([EXE, *args], capture_output=True, text=True, env=ENV, check=False, timeout=60)


def decode_png(path: Path) -> tuple[int, int, bytes]:
    data = path.read_bytes()
    assert data[:8] == b"\x89PNG\r\n\x1a\n"
    pos, idat, w, h = 8, b"", 0, 0
    while pos < len(data):
        (n,) = struct.unpack(">I", data[pos : pos + 4])
        kind, body = data[pos + 4 : pos + 8], data[pos + 8 : pos + 8 + n]
        (crc,) = struct.unpack(">I", data[pos + 8 + n : pos + 12 + n])
        assert zlib.crc32(kind + body) == crc
        if kind == b"IHDR":
            w, h, depth, ctype = struct.unpack(">IIBB", body[:10])
            assert (depth, ctype) == (8, 2)
        if kind == b"IDAT":
            idat += body
        pos += 12 + n
    return w, h, zlib.decompress(idat)


class Cli(unittest.TestCase):
    def test_fixture_list_is_the_explicit_manifest(self):
        out = run("--list-fixtures")
        self.assertEqual(out.returncode, 0)
        self.assertEqual(out.stdout.split(), EXPECTED_FIXTURES)

    def test_capture_writes_native_410_by_502_png(self):
        with tempfile.TemporaryDirectory() as tmp:
            png = Path(tmp) / "x.png"
            out = run("--locale", "en", "--fixture", "remoteLocked", "--capture", str(png))
            self.assertEqual(out.returncode, 0, out.stderr)
            w, h, raw = decode_png(png)
            self.assertEqual((w, h), (410, 502))
            self.assertEqual(len(raw), (410 * 3 + 1) * 502)

    def test_two_fresh_processes_capture_identical_pixels(self):
        with tempfile.TemporaryDirectory() as tmp:
            a, b = Path(tmp) / "a.png", Path(tmp) / "b.png"
            for target in (a, b):
                self.assertEqual(run("--locale", "pt-BR", "--fixture", "pairing", "--capture", str(target)).returncode, 0)
            self.assertEqual(a.read_bytes(), b.read_bytes())

    def test_every_fixture_and_locale_captures(self):
        with tempfile.TemporaryDirectory() as tmp:
            for locale in ("es-ES", "en", "pt-BR"):
                for fixture in EXPECTED_FIXTURES:
                    png = Path(tmp) / f"{locale}-{fixture}.png"
                    out = run("--locale", locale, "--fixture", fixture, "--capture", str(png))
                    self.assertEqual(out.returncode, 0, f"{locale} {fixture}: {out.stderr}")
                    self.assertEqual(decode_png(png)[:2], (410, 502))

    def test_locale_changes_pixels_but_lock_equals_remote_locked(self):
        with tempfile.TemporaryDirectory() as tmp:
            shot = {}
            for locale, fixture in (("en", "lock"), ("en", "remoteLocked"), ("es-ES", "lock")):
                png = Path(tmp) / f"{locale}-{fixture}.png"
                run("--locale", locale, "--fixture", fixture, "--capture", str(png))
                shot[(locale, fixture)] = png.read_bytes()
            self.assertEqual(shot[("en", "lock")], shot[("en", "remoteLocked")])
            self.assertNotEqual(shot[("en", "lock")], shot[("es-ES", "lock")])

    def test_bad_arguments_fail_clearly(self):
        self.assertEqual(run("--fixture", "nope", "--capture", "/dev/null").returncode, 2)
        self.assertIn("unknown fixture", run("--fixture", "nope", "--capture", "/dev/null").stderr)
        self.assertEqual(run("--capture", "x.png").returncode, 2)
        self.assertEqual(run("--locale", "fr").returncode, 2)
        self.assertEqual(run("--bogus").returncode, 2)

    def test_smoke_reports_410_by_502(self):
        out = run("--smoke", "--locale", "pt-BR")
        self.assertEqual(out.returncode, 0, out.stderr)
        self.assertIn("window=410x502 buffer=410x502 locale=pt-BR driver=dummy", out.stdout)

    def test_default_launch_goes_through_startup_without_hid(self):
        out = run("--smoke")
        self.assertEqual(out.returncode, 0)
        self.assertNotIn("report", out.stdout)  # booting emits no HID


if __name__ == "__main__":
    unittest.main()
