"""Firmware artifact packaging on a fake build directory."""

from __future__ import annotations

import hashlib
import importlib.util
import json
import os
import tempfile
import unittest
from pathlib import Path

ROOT = Path(os.environ["PADEL_WATCH_ROOT"])
SPEC = importlib.util.spec_from_file_location("package", ROOT / "tools/firmware/package.py")
package = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(package)

SHA = "0123456789abcdef0123456789abcdef01234567"
FLASHER_ARGS = {
    "flash_settings": {"flash_mode": "dio", "flash_size": "32MB", "flash_freq": "80m"},
    "flash_files": {
        "0x0": "bootloader/bootloader.bin",
        "0x20000": "padel_watch.bin",
        "0x8000": "partition_table/partition-table.bin",
    },
    "app": {"offset": "0x20000", "file": "padel_watch.bin"},
    "extra_esptool_args": {"chip": "esp32s3"},
}


class PackageTest(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        tmp = Path(self._tmp.name)
        self.build = tmp / "build"
        self.out = tmp / "out"
        for rel in package.BUILD_FILES:
            path = self.build / rel
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(rel.encode() * 10)
        (self.build / "flasher_args.json").write_text(json.dumps(FLASHER_ARGS), encoding="utf-8")
        # An NVS dump or backup next to the build must never be packaged.
        (self.build / "nvs-dump.bin").write_bytes(b"secret")
        (self.build / "factory-backup.bin").write_bytes(b"secret")

    def run_package(self):
        return package.package(self.build, self.out, git_sha=SHA, dirty=False)

    def test_contents_and_checksums(self):
        target = self.run_package()
        version = package.read_version(ROOT)
        self.assertEqual(target.name, f"padel-watch-fw-v{version}-{SHA[:7]}")
        expected = set(package.ALLOWED)
        found = {p.relative_to(target).as_posix() for p in target.rglob("*") if p.is_file()}
        self.assertEqual(found, expected)

        lines = (target / "SHA256SUMS").read_text(encoding="utf-8").splitlines()
        listed = {}
        for line in lines:
            digest, name = line.split("  ", 1)
            listed[name] = digest
            self.assertEqual(hashlib.sha256((target / name).read_bytes()).hexdigest(), digest, name)
        self.assertEqual(set(listed), expected - {"SHA256SUMS"})

    def test_build_info_matches_flasher_args(self):
        info = json.loads((self.run_package() / "build-info.json").read_text(encoding="utf-8"))
        self.assertEqual(info["version"], package.read_version(ROOT))
        self.assertEqual(info["git_sha"], SHA)
        self.assertEqual(info["chip"], "esp32s3")
        self.assertEqual(info["flash_size"], "32MB")
        self.assertEqual(info["esp_idf"], {"tag": "v5.5.5", "commit": package.IDF_COMMIT})
        self.assertEqual(info["lvgl"], "9.5.0")
        self.assertEqual(info["esp_lvgl_port"], "2.9.3")
        self.assertEqual(info["bsp"], {"waveshare/esp32_s3_touch_amoled_2_06": "2.0.1"})
        self.assertEqual(info["flash_offsets"], FLASHER_ARGS["flash_files"])
        self.assertEqual(list(info["flash_offsets"]), ["0x0", "0x8000", "0x20000"])
        app = (self.build / "padel_watch.bin").stat().st_size
        self.assertEqual(info["app"]["size_bytes"], app)
        self.assertEqual(info["app"]["free_bytes"], info["app"]["partition_size_bytes"] - app)
        self.assertEqual(info["settings_partition"]["name"], "padelcfg")
        self.assertEqual(info["hardware_validation"], "NOT RUN")

    def test_pr_head_sha_names_the_artifact_and_is_recorded(self):
        head = "fedcba9876543210fedcba9876543210fedcba98"
        target = package.package(self.build, self.out, git_sha=SHA, dirty=False, head_sha=head)
        self.assertTrue(target.name.endswith(f"-{head[:7]}"))
        info = json.loads((target / "build-info.json").read_text(encoding="utf-8"))
        self.assertEqual(info["git_sha"], SHA)
        self.assertEqual(info["git_head_sha"], head)

    def test_head_sha_defaults_to_git_sha_and_env_is_validated(self):
        info = json.loads((self.run_package() / "build-info.json").read_text(encoding="utf-8"))
        self.assertEqual(info["git_head_sha"], SHA)
        os.environ["PR_HEAD_SHA"] = "not-a-sha"
        self.addCleanup(os.environ.pop, "PR_HEAD_SHA", None)
        with self.assertRaises(package.PackageError):
            self.run_package()

    def test_missing_file_fails(self):
        for rel in ("bootloader/bootloader.bin", "padel_watch.map", "sdkconfig"):
            with self.subTest(rel=rel):
                (self.build / rel).unlink()
                with self.assertRaises(package.PackageError) as ctx:
                    self.run_package()
                self.assertIn(rel, str(ctx.exception))
                (self.build / rel).write_bytes(b"x")

    def test_unpackaged_flash_file_fails(self):
        args = json.loads(json.dumps(FLASHER_ARGS))
        args["flash_files"]["0x300000"] = "nvs-dump.bin"
        (self.build / "flasher_args.json").write_text(json.dumps(args), encoding="utf-8")
        with self.assertRaises(package.PackageError):
            self.run_package()

    def write_flash_files(self, flash_files):
        args = json.loads(json.dumps(FLASHER_ARGS))
        args["flash_files"] = flash_files
        (self.build / "flasher_args.json").write_text(json.dumps(args), encoding="utf-8")

    def test_flash_layout_must_be_exact(self):
        good = FLASHER_ARGS["flash_files"]
        cases = {
            "missing image": {k: v for k, v in good.items() if k != "0x8000"},
            "wrong offset": {("0x9000" if k == "0x8000" else k): v for k, v in good.items()},
            "wrong file": {**good, "0x8000": "padel_watch.elf"},
            "extra entry": {**good, "0x300000": "sdkconfig"},
        }
        for label, flash_files in cases.items():
            with self.subTest(label):
                self.write_flash_files(flash_files)
                with self.assertRaises(package.PackageError):
                    self.run_package()

    def test_flash_offset_spelling_is_normalised(self):
        self.write_flash_files({"0x00": "bootloader/bootloader.bin",
                                "0x8000": "partition_table/partition-table.bin",
                                "0x020000": "padel_watch.bin"})
        self.run_package()

    def test_oversized_app_fails(self):
        (self.build / "padel_watch.bin").write_bytes(b"x" * (0x400000 + 1))
        with self.assertRaises(package.PackageError):
            self.run_package()

    def test_rerun_replaces_previous_output(self):
        first = self.run_package()
        (first / "stray.bin").write_bytes(b"x")
        second = self.run_package()
        self.assertFalse((second / "stray.bin").exists())


if __name__ == "__main__":
    unittest.main()
