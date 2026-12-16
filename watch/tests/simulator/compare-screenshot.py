#!/usr/bin/env python3
"""Compare a simulator capture with an approved design PNG, honestly.

A pixel is *unmatched* when no pixel within RADIUS px in the other image has a maximum
channel delta <= TOLERANCE. Both directions count (actual vs expected and expected vs
actual), so a missing control and an extra control both fail. The gate requires at most
GLOBAL_MAX percent unmatched overall and at most REGION_MAX percent in each authored
critical region. The numbers below are the plan's ceilings; the tests pin them, and
nothing here loosens a threshold to hide a wrong colour, layout, state or copy.

  compare-screenshot.py compare --actual A.png --expected E.png [--regions JSON-OBJECT]
                                [--artifacts DIR --name NAME]
  A manifest entry with "mode": "regions-only" applies the unchanged region ceiling to its
  authored regions and skips the global one; only fixtures in REGIONS_ONLY_ALLOWED may use it.

  compare-screenshot.py fixture --exe SIM --locale L --fixture F --manifest screens.json
                                --screens-dir DIR [--artifacts DIR]

Exit status: 0 pass, 1 mismatch, 2 usage or input error. No automatic rebaseline.
"""

from __future__ import annotations

import argparse
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image, ImageChops

RADIUS = 2
TOLERANCE = 32
GLOBAL_MAX = 5.0
REGION_MAX = 15.0

Rect = tuple[int, int, int, int]  # x, y, w, h

# Fixtures whose HID frame legitimately differs from a sync-only reference outside the status
# bar and message strip. They compare those regions only; nothing else may use this mode.
REGIONS_ONLY_ALLOWED = frozenset({"lowbat", "nobattery"})


class Mismatch(Exception):
    pass


def load_rgb(path: Path) -> Image.Image:
    with Image.open(path) as img:
        return img.convert("RGB")


def _max_channel_delta(a: Image.Image, b: Image.Image) -> Image.Image:
    diff = ImageChops.difference(a, b)
    r, g, bl = diff.split()
    return ImageChops.lighter(ImageChops.lighter(r, g), bl)


def unmatched_pixels(a: Image.Image, b: Image.Image) -> set[tuple[int, int]]:
    """Pixels of `a` with no similar pixel within RADIUS in `b`."""
    w, h = a.size
    far = _max_channel_delta(a, b).point(lambda v: 255 if v > TOLERANCE else 0)
    ap, bp = a.load(), b.load()
    out: set[tuple[int, int]] = set()
    fp = far.load()
    for y in range(h):
        for x in range(w):
            if fp[x, y] == 0:
                continue  # already close at the same position
            pa = ap[x, y]
            found = False
            for ny in range(max(0, y - RADIUS), min(h, y + RADIUS + 1)):
                for nx in range(max(0, x - RADIUS), min(w, x + RADIUS + 1)):
                    pb = bp[nx, ny]
                    if (abs(pa[0] - pb[0]) <= TOLERANCE and abs(pa[1] - pb[1]) <= TOLERANCE
                            and abs(pa[2] - pb[2]) <= TOLERANCE):
                        found = True
                        break
                if found:
                    break
            if not found:
                out.add((x, y))
    return out


def compare(actual: Image.Image, expected: Image.Image, regions: dict[str, Rect], regions_only: bool = False) -> dict:
    if actual.size != expected.size:
        raise Mismatch(f"size {actual.size} != reference {expected.size}")
    w, h = actual.size
    ua = unmatched_pixels(actual, expected)
    ub = unmatched_pixels(expected, actual)

    def pct(rect: Rect | None) -> float:
        if rect is None:
            count, area = len(ua) + len(ub), w * h
        else:
            x, y, rw, rh = rect
            inside = lambda p: x <= p[0] < x + rw and y <= p[1] < y + rh  # noqa: E731
            count = sum(1 for p in ua if inside(p)) + sum(1 for p in ub if inside(p))
            area = rw * rh
        return 100.0 * count / (2 * area)

    report = {
        "size": [w, h],
        "global": round(pct(None), 3),
        "regions": {name: round(pct(rect), 3) for name, rect in regions.items()},
        "unmatched": {"actual": len(ua), "expected": len(ub)},
        "limits": {"global": GLOBAL_MAX, "region": REGION_MAX, "radius": RADIUS, "tolerance": TOLERANCE},
    }
    failures = []
    if regions_only and not regions:
        raise Mismatch("regions-only comparison needs authored regions")
    report["mode"] = "regions-only" if regions_only else "full"
    if report["global"] > GLOBAL_MAX and not regions_only:
        failures.append(f"global {report['global']}% > {GLOBAL_MAX}%")
    for name, value in report["regions"].items():
        if value > REGION_MAX:
            failures.append(f"region {name} {value}% > {REGION_MAX}%")
    report["failures"] = failures
    report["_masks"] = (ua, ub)
    return report


def write_artifacts(directory: Path, name: str, actual: Image.Image, expected: Image.Image, report: dict) -> None:
    directory.mkdir(parents=True, exist_ok=True)
    actual.save(directory / f"{name}.actual.png")
    expected.save(directory / f"{name}.expected.png")
    if actual.size == expected.size:
        ua, ub = report["_masks"]
        diff = Image.new("RGB", actual.size, (0, 0, 0))
        px = diff.load()
        for x, y in ua:
            px[x, y] = (255, 0, 0)  # only in actual
        for x, y in ub:
            px[x, y] = (0, 160, 255) if px[x, y] == (0, 0, 0) else (255, 0, 255)  # only in expected / both
        diff.save(directory / f"{name}.diff.png")
    public = {k: v for k, v in report.items() if not k.startswith("_")}
    (directory / f"{name}.report.json").write_text(json.dumps(public, indent=2) + "\n", encoding="utf-8")


def parse_regions(raw: dict | None) -> dict[str, Rect]:
    return {name: tuple(int(v) for v in rect) for name, rect in (raw or {}).items()}  # type: ignore[misc]


def cmd_compare(args: argparse.Namespace) -> int:
    try:
        actual, expected = load_rgb(args.actual), load_rgb(args.expected)
        report = compare(actual, expected, parse_regions(json.loads(args.regions) if args.regions else None))
    except Mismatch as err:
        print(f"MISMATCH {err}", file=sys.stderr)
        return 1
    except (OSError, ValueError) as err:
        print(f"ERROR {err}", file=sys.stderr)
        return 2
    if args.artifacts and args.name and (report["failures"] or args.always):
        write_artifacts(args.artifacts, args.name, actual, expected, report)
    print(json.dumps({k: v for k, v in report.items() if not k.startswith("_")}))
    return 1 if report["failures"] else 0


def capture(exe: str, locale: str, fixture: str, out: Path) -> None:
    env = dict(os.environ, SDL_VIDEODRIVER="dummy")
    run = subprocess.run([exe, "--locale", locale, "--fixture", fixture, "--capture", str(out)],
                         capture_output=True, text=True, env=env, check=False, timeout=120)
    if run.returncode != 0:
        raise Mismatch(f"simulator exited {run.returncode}: {run.stderr.strip()}")


def cmd_fixture(args: argparse.Namespace) -> int:
    manifest = json.loads(Path(args.manifest).read_text(encoding="utf-8"))
    entry = manifest["fixtures"].get(args.fixture)
    folder = manifest["locales"].get(args.locale)
    if entry is None or folder is None:
        print(f"ERROR unknown fixture/locale {args.fixture}/{args.locale}", file=sys.stderr)
        return 2
    regions_only = entry.get("mode") == "regions-only"
    if entry.get("mode") not in (None, "regions-only"):
        print(f"ERROR unknown compare mode {entry.get('mode')!r} for {args.fixture}", file=sys.stderr)
        return 2
    if regions_only and args.fixture not in REGIONS_ONLY_ALLOWED:
        print(f"ERROR regions-only mode is not allowed for {args.fixture}", file=sys.stderr)
        return 2
    reference = Path(args.screens_dir) / folder / entry["reference"]
    name = f"{args.locale}.{args.fixture}"
    artifacts = Path(args.artifacts) if args.artifacts else None
    with tempfile.TemporaryDirectory() as tmp:
        first, second = Path(tmp) / "a.png", Path(tmp) / "b.png"
        try:
            capture(args.exe, args.locale, args.fixture, first)
            capture(args.exe, args.locale, args.fixture, second)  # fresh process: repeatability
            a, b = load_rgb(first), load_rgb(second)
            if a.size != b.size or ImageChops.difference(a, b).getbbox() is not None:
                raise Mismatch("two fresh-process captures differ")
            expected = load_rgb(reference)
            report = compare(a, expected, parse_regions(entry["regions"]), regions_only)
        except Mismatch as err:
            if artifacts:
                artifacts.mkdir(parents=True, exist_ok=True)
                (artifacts / f"{name}.error.txt").write_text(str(err) + "\n", encoding="utf-8")
                if first.exists():
                    load_rgb(first).save(artifacts / f"{name}.actual.png")
            print(f"MISMATCH {name}: {err}", file=sys.stderr)
            return 1
        if artifacts and (report["failures"] or args.always):
            write_artifacts(artifacts, name, a, expected, report)
    summary = {k: v for k, v in report.items() if not k.startswith("_")}
    print(f"{name}: {summary['mode']} global {summary['global']}% regions {summary['regions']}")
    if report["failures"]:
        print("MISMATCH " + "; ".join(report["failures"]), file=sys.stderr)
        return 1
    return 0


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = parser.add_subparsers(dest="command", required=True)
    c = sub.add_parser("compare")
    c.add_argument("--actual", required=True, type=Path)
    c.add_argument("--expected", required=True, type=Path)
    c.add_argument("--regions")
    c.add_argument("--artifacts", type=Path)
    c.add_argument("--name")
    c.add_argument("--always", action="store_true", help="write artifacts even on success")
    f = sub.add_parser("fixture")
    f.add_argument("--exe", required=True)
    f.add_argument("--locale", required=True)
    f.add_argument("--fixture", required=True)
    f.add_argument("--manifest", required=True)
    f.add_argument("--screens-dir", required=True)
    f.add_argument("--artifacts")
    f.add_argument("--always", action="store_true")
    args = parser.parse_args(argv)
    return cmd_compare(args) if args.command == "compare" else cmd_fixture(args)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
