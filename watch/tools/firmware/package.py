#!/usr/bin/env python3
"""Packages a finished firmware build into a versioned, checksummed artifact directory.

Usage: package.py BUILD_DIR OUT_DIR
Creates OUT_DIR/padel-watch-fw-v<version>-<shortsha>/ (shortsha: PR head commit when
PR_HEAD_SHA is set, since GITHUB_SHA is then a synthetic merge commit) with the flashable binaries (same
relative layout as the build, so `@flash_args` works from inside it), the ELF and map for
debugging, the effective sdkconfig, dependencies.lock, build-info.json and SHA256SUMS.

Only an explicit allow-list is copied: no NVS dump, factory backup or other local file can
end up in an artifact. Hardware validation is always recorded as NOT RUN here; only the lab
checklist (docs/simulator-setup.md section 5) may change that.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

WATCH = Path(__file__).resolve().parents[2]
PROJECT = WATCH / "targets/firmware"

# Keep in sync with build.sh and tools/toolchain-smoke/run.sh (test_firmware_config.py checks it).
IDF_TAG = "v5.5.5"
IDF_COMMIT = "b774170ff46c393eeb5e495ea37936038d3f4f4f"

# Relative to the build dir; the three flashable images come from flasher_args.json too.
BUILD_FILES = [
    "bootloader/bootloader.bin",
    "partition_table/partition-table.bin",
    "padel_watch.bin",
    "padel_watch.elf",
    "padel_watch.map",
    "flasher_args.json",
    "flash_args",
    "sdkconfig",
]
# The only valid flash layout (docs/firmware-flash.md): offset -> image.
FLASH_LAYOUT = {
    0x0: "bootloader/bootloader.bin",
    0x8000: "partition_table/partition-table.bin",
    0x20000: "padel_watch.bin",
}
LOCK_NAME = "dependencies.lock"
# Everything the artifact may contain besides the two generated files.
ALLOWED = set(BUILD_FILES) | {LOCK_NAME, "build-info.json", "SHA256SUMS"}
HARDWARE_STATE = "NOT RUN"


class PackageError(Exception):
    pass


def read_version(watch: Path) -> str:
    text = (watch / "cmake/version.cmake").read_text(encoding="utf-8")
    match = re.search(r"set\(PADEL_WATCH_VERSION (\d+\.\d+\.\d+)\)", text)
    if not match:
        raise PackageError("cmake/version.cmake does not define PADEL_WATCH_VERSION")
    return match.group(1)


def read_pins(project: Path) -> dict[str, str]:
    pins: dict[str, str] = {}
    for line in (project / "main/idf_component.yml").read_text(encoding="utf-8").splitlines():
        match = re.match(r"""\s+([\w/]+):\s*["']([^"']+)["']""", line)
        if match:
            pins[match.group(1)] = match.group(2)
    for key in ("waveshare/esp32_s3_touch_amoled_2_06", "lvgl/lvgl", "espressif/esp_lvgl_port"):
        if key not in pins:
            raise PackageError(f"idf_component.yml has no pin for {key}")
    return pins


def read_partitions(project: Path) -> dict[str, dict[str, int]]:
    parts: dict[str, dict[str, int]] = {}
    for line in (project / "partitions.csv").read_text(encoding="utf-8").splitlines():
        line = line.split("#", 1)[0].strip()
        if not line:
            continue
        cells = [c.strip() for c in line.split(",")]
        if len(cells) >= 5:
            parts[cells[0]] = {"offset": int(cells[3], 0), "size": int(cells[4], 0)}
    return parts


def git_revision(watch: Path) -> tuple[str, bool]:
    """Full commit SHA and whether the working tree has local changes."""
    sha = os.environ.get("PADEL_GIT_SHA") or os.environ.get("GITHUB_SHA")
    dirty = False
    try:
        if not sha:
            sha = subprocess.run(["git", "-C", str(watch), "rev-parse", "HEAD"], check=True,
                                 capture_output=True, text=True).stdout.strip()
        status = subprocess.run(["git", "-C", str(watch), "status", "--porcelain", "--", str(watch)],
                                check=True, capture_output=True, text=True).stdout
        dirty = bool(status.strip())
    except (OSError, subprocess.CalledProcessError):
        pass
    if not sha or not re.fullmatch(r"[0-9a-f]{7,40}", sha):
        raise PackageError("cannot determine the git commit (set PADEL_GIT_SHA)")
    return sha, dirty


def head_revision(git_sha: str) -> str:
    """The commit a reader can find on the branch: the PR head when CI sets it, else git_sha."""
    head = os.environ.get("PR_HEAD_SHA") or git_sha
    if not re.fullmatch(r"[0-9a-f]{7,40}", head):
        raise PackageError("PR_HEAD_SHA is not a git commit SHA")
    return head


def sha256_of(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest()


def package(build_dir: Path, out_dir: Path, *, watch: Path = WATCH, project: Path = PROJECT,
            git_sha: str | None = None, dirty: bool | None = None,
            head_sha: str | None = None) -> Path:
    version = read_version(watch)
    if git_sha is None:
        git_sha, dirty = git_revision(watch)
    head_sha = head_sha or head_revision(git_sha)
    pins = read_pins(project)
    partitions = read_partitions(project)

    missing = [name for name in BUILD_FILES if not (build_dir / name).is_file()]
    if not (project / LOCK_NAME).is_file():
        missing.append(f"{project.name}/{LOCK_NAME}")
    if missing:
        raise PackageError("missing build outputs: " + ", ".join(missing))

    args = json.loads((build_dir / "flasher_args.json").read_text(encoding="utf-8"))
    flash_files = args["flash_files"]
    try:
        actual_flash = {int(offset, 0): rel for offset, rel in flash_files.items()}
    except ValueError as error:
        raise PackageError(f"flasher_args.json has an invalid flash offset: {error}") from error
    if len(actual_flash) != len(flash_files) or actual_flash != FLASH_LAYOUT:
        raise PackageError(
            "flasher_args.json flash_files must be exactly "
            + ", ".join(f"{hex(o)}={f}" for o, f in FLASH_LAYOUT.items())
            + "; got " + ", ".join(f"{o}={f}" for o, f in flash_files.items()))
    settings = args["flash_settings"]
    app_size = (build_dir / args["app"]["file"]).stat().st_size
    factory = partitions.get("factory")
    padelcfg = partitions.get("padelcfg")
    if not factory or not padelcfg:
        raise PackageError("partitions.csv needs factory and padelcfg")
    if int(args["app"]["offset"], 0) != factory["offset"]:
        raise PackageError("app offset in flasher_args.json differs from partitions.csv")
    if app_size > factory["size"]:
        raise PackageError(f"app image {app_size} bytes does not fit the {factory['size']} byte partition")

    name = f"padel-watch-fw-v{version}-{head_sha[:7]}"
    target = out_dir / name
    if target.exists():
        shutil.rmtree(target)
    target.mkdir(parents=True)
    for rel in BUILD_FILES:
        (target / rel).parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(build_dir / rel, target / rel)
    shutil.copyfile(project / LOCK_NAME, target / LOCK_NAME)

    info = {
        "name": name,
        "version": version,
        "git_sha": git_sha,
        "git_head_sha": head_sha,
        "git_dirty": bool(dirty),
        "chip": args["extra_esptool_args"]["chip"],
        "flash_size": settings["flash_size"],
        "flash_mode": settings["flash_mode"],
        "flash_freq": settings["flash_freq"],
        "esp_idf": {"tag": IDF_TAG, "commit": IDF_COMMIT},
        "bsp": {"waveshare/esp32_s3_touch_amoled_2_06": pins["waveshare/esp32_s3_touch_amoled_2_06"]},
        "lvgl": pins["lvgl/lvgl"],
        "esp_lvgl_port": pins["espressif/esp_lvgl_port"],
        "flash_offsets": {offset: rel for offset, rel in sorted(flash_files.items(), key=lambda i: int(i[0], 0))},
        "app": {
            "file": args["app"]["file"],
            "offset": args["app"]["offset"],
            "size_bytes": app_size,
            "partition_size_bytes": factory["size"],
            "free_bytes": factory["size"] - app_size,
        },
        "settings_partition": {
            "name": "padelcfg",
            "offset": hex(padelcfg["offset"]),
            "size": hex(padelcfg["size"]),
        },
        "hardware_validation": HARDWARE_STATE,
    }
    (target / "build-info.json").write_text(json.dumps(info, indent=2) + "\n", encoding="utf-8")

    files = sorted(p.relative_to(target).as_posix() for p in target.rglob("*")
                   if p.is_file() and p.name != "SHA256SUMS")
    stray = [f for f in files if f not in ALLOWED]
    if stray:
        raise PackageError("unexpected files in artifact: " + ", ".join(stray))
    sums = "".join(f"{sha256_of(target / rel)}  {rel}\n" for rel in files)
    (target / "SHA256SUMS").write_text(sums, encoding="utf-8")
    return target


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("build_dir", type=Path)
    parser.add_argument("out_dir", type=Path)
    ns = parser.parse_args(argv)
    try:
        target = package(ns.build_dir.resolve(), ns.out_dir.resolve())
    except PackageError as error:
        print(f"package.py: {error}", file=sys.stderr)
        return 1
    print(f"packaged {target}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
