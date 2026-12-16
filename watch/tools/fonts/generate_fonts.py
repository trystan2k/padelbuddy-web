#!/usr/bin/env python3
"""Generate LVGL C fonts for the score-free HID text styles.

  generate_fonts.py generate --tokens F --catalogs D --font-dir D --out D --work D
  generate_fonts.py check    --tokens F --catalogs D --font-dir D --out D
  generate_fonts.py list-glyphs --tokens F --catalogs D [--out FILE]   # "style codepoint" per line
  generate_fonts.py list-upper  --tokens F --catalogs D [--out FILE]   # "text<TAB>TEXT" per line

Inputs: pinned Barlow Semi Condensed TTFs (hash-checked against fonts.lock.json),
the design tokens, the catalogs and the style list. Output: one `pb_font_<style>.c`
per style, a typed registry and a manifest. Generation is deterministic: the
converter always runs with the same relative file names, so two clean build
directories produce identical bytes.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "i18n"))
from catalog import (  # noqa: E402
    LOCALES,
    CatalogError,
    glyph_ranges,
    in_ranges,
    parse_ranges,
    load_catalogs,
    load_tokens,
)

MANIFEST = "fonts.manifest.json"
REGISTRY_HEADER = "fonts.gen.h"
REGISTRY_SOURCE = "fonts.gen.cpp"


def sha256_file(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def load_json(path: Path) -> dict:
    return json.loads(path.read_text(encoding="utf-8"))


def verify_fonts(font_dir: Path, lock: dict) -> None:
    for name, want in lock["files"].items():
        path = font_dir / name
        if not path.is_file():
            raise CatalogError(f"font asset {name} missing in {font_dir}")
        got = sha256_file(path)
        if got != want:
            raise CatalogError(f"font asset {name} sha256 {got} != pinned {want}")


def style_specs(tokens: dict, styles: list[str], lock: dict) -> list[dict]:
    specs = []
    for name in styles:
        spec = tokens["font"].get(name)
        if not spec or spec.get("family") != "ui":
            raise CatalogError(f"style {name!r} is not a Barlow Semi Condensed token")
        ttf = lock["weights"].get(str(spec["weight"]))
        if ttf is None:
            raise CatalogError(f"style {name!r}: no pinned TTF for weight {spec['weight']}")
        specs.append(
            {
                "name": name,
                "ttf": ttf,
                "size": spec["size"],
                "upper": spec.get("case") == "upper",
            }
        )
    return specs


def required_codepoints(tokens: dict, catalogs_dir: Path, upper: bool) -> list[int]:
    """Catalog glyphs (case-transformed for upper styles) plus printable ASCII for
    placeholder values and the design's typography/punctuation ranges."""
    cat = load_catalogs(catalogs_dir, tokens)
    chars: set[int] = set(range(0x20, 0x7F))
    allowed = glyph_ranges(tokens)
    typography = parse_ranges(load_json(HERE / "styles.json")["typography"])
    for low, high in typography:
        for cp in range(low, high + 1):
            if not in_ranges(cp, allowed):
                raise CatalogError(f"typography U+{cp:04X} is outside the design glyph ranges")
            chars.add(cp)
    for locale in LOCALES:
        for text in cat.texts[locale].values():
            chars.update(ord(c) for c in (text.upper() if upper else text))
    return sorted(chars)


def to_ranges(codepoints: list[int]) -> str:
    runs: list[list[int]] = []
    for cp in codepoints:
        if runs and cp == runs[-1][1] + 1:
            runs[-1][1] = cp
        else:
            runs.append([cp, cp])
    return ",".join(f"0x{a:X}" if a == b else f"0x{a:X}-0x{b:X}" for a, b in runs)


def inputs_digest(tokens_path: Path, catalogs_dir: Path, font_dir: Path, lock: dict) -> str:
    h = hashlib.sha256()
    parts = [
        HERE / "generate_fonts.py",
        HERE / "fonts.lock.json",
        HERE / "styles.json",
        HERE / "package-lock.json",
        tokens_path,
    ]
    parts += [catalogs_dir / f"{loc}.json" for loc in LOCALES]
    parts += [font_dir / name for name in sorted(lock["files"])]
    for part in parts:
        h.update(part.name.encode() + b"\0" + part.read_bytes() + b"\0")
    return h.hexdigest()


def find_node(version: str) -> Path:
    candidates = [shutil.which("node")]
    mise = shutil.which("mise")
    if mise:
        probe = subprocess.run(
            [mise, "where", f"node@{version}"], capture_output=True, text=True, check=False
        )
        if probe.returncode == 0 and probe.stdout.strip():
            candidates.append(str(Path(probe.stdout.strip()) / "bin" / "node"))
    for candidate in candidates:
        if not candidate:
            continue
        out = subprocess.run([candidate, "--version"], capture_output=True, text=True, check=False)
        if out.returncode == 0 and out.stdout.strip() == f"v{version}":
            return Path(candidate)
    raise CatalogError(
        f"Node {version} is required for lv_font_conv (found none on PATH or via mise)"
    )


def _package_stamp() -> str:
    """Identity of the checked-in converter install inputs."""
    h = hashlib.sha256()
    for name in ("package.json", "package-lock.json"):
        h.update(name.encode() + b"\0" + (HERE / name).read_bytes() + b"\0")
    return h.hexdigest()


def ensure_converter(work: Path, node: Path, version: str) -> Path:
    """`npm ci` from the checked-in lockfile into the build tree, reused only while the
    installed copy was made from the same package.json and package-lock.json."""
    tool_dir = work / "lv_font_conv"
    exe = tool_dir / "node_modules" / "lv_font_conv" / "lv_font_conv.js"
    stamp_file = tool_dir / ".package-stamp"
    stamp = _package_stamp()
    if exe.is_file() and stamp_file.is_file() and stamp_file.read_text().strip() == stamp:
        return exe
    if (tool_dir / "node_modules").exists():
        shutil.rmtree(tool_dir / "node_modules")  # never mix an old install with a new lockfile
    stamp_file.unlink(missing_ok=True)
    tool_dir.mkdir(parents=True, exist_ok=True)
    for name in ("package.json", "package-lock.json"):
        shutil.copyfile(HERE / name, tool_dir / name)
    env = dict(os.environ, PATH=f"{node.parent}{os.pathsep}{os.environ['PATH']}")
    npm = node.parent / "npm"
    subprocess.run(
        [str(npm), "ci", "--ignore-scripts", "--no-audit", "--no-fund"],
        cwd=tool_dir,
        env=env,
        check=True,
    )
    pkg = json.loads((tool_dir / "node_modules" / "lv_font_conv" / "package.json").read_text())
    if pkg["version"] != version:
        raise CatalogError(f"lv_font_conv {pkg['version']} != pinned {version}")
    stamp_file.write_text(stamp + "\n")  # written last: a failed install is retried
    return exe


def convert(node: Path, exe: Path, font_dir: Path, spec: dict, ranges: str, out: Path) -> None:
    with tempfile.TemporaryDirectory() as tmp:
        cwd = Path(tmp)
        shutil.copyfile(font_dir / spec["ttf"], cwd / "font.ttf")
        output = f"pb_font_{spec['name']}.c"
        subprocess.run(
            [
                str(node),
                str(exe),
                "--font", "font.ttf",
                "--size", str(spec["size"]),
                "--bpp", str(spec["bpp"]),
                "--format", "lvgl",
                "--lv-font-name", f"pb_font_{spec['name']}",
                "--lv-include", "lvgl.h",
                "--no-compress",
                "-r", ranges,
                "-o", output,
            ],
            cwd=cwd,
            check=True,
        )
        shutil.copyfile(cwd / output, out / output)


def render_registry(specs: list[dict], digest: str) -> tuple[str, str]:
    banner = (
        "// Generated by watch/tools/fonts/generate_fonts.py. Do not edit.\n"
        f"// inputs sha256: {digest}\n"
    )
    h = [banner, "#pragma once\n\n#include <cstddef>\n\n#include \"lvgl.h\"\n\n"]
    h.append("namespace padel::fonts {\n\n")
    h.append("struct StyleFont {\n  const char* name;\n  const lv_font_t* font;\n  bool upper;\n};\n\n")
    h.append(f"inline constexpr std::size_t kStyleFontCount = {len(specs)};\n")
    h.append("extern const StyleFont kStyleFonts[kStyleFontCount];\n\n}  // namespace padel::fonts\n")
    c = [banner, f'#include "{REGISTRY_HEADER}"\n\nextern "C" {{\n']
    c += [f"LV_FONT_DECLARE(pb_font_{s['name']})\n" for s in specs]
    c.append("}\n\nnamespace padel::fonts {\n\n")
    c.append("const StyleFont kStyleFonts[kStyleFontCount] = {\n")
    for s in specs:
        c.append(f"    {{\"{s['name']}\", &pb_font_{s['name']}, {'true' if s['upper'] else 'false'}}},\n")
    c.append("};\n\n}  // namespace padel::fonts\n")
    return "".join(h), "".join(c)


def collect(args: argparse.Namespace):
    lock = load_json(HERE / "fonts.lock.json")
    verify_fonts(args.font_dir, lock)
    tokens = load_tokens(args.tokens)
    styles = load_json(HERE / "styles.json")["styles"]
    specs = style_specs(tokens, styles, lock)
    for spec in specs:
        spec["bpp"] = tokens["font"]["bpp"]
    return lock, tokens, specs, inputs_digest(args.tokens, args.catalogs, args.font_dir, lock)


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("command", choices=("generate", "check", "list-glyphs", "list-upper"))
    parser.add_argument("--tokens", required=True, type=Path)
    parser.add_argument("--catalogs", required=True, type=Path)
    parser.add_argument("--font-dir", type=Path)
    parser.add_argument("--out", type=Path)
    parser.add_argument("--work", type=Path, help="build-tree cache for the converter install")
    args = parser.parse_args(argv)
    try:
        if args.command == "list-upper":
            cat = load_catalogs(args.catalogs, load_tokens(args.tokens))
            pairs = sorted({t for loc in LOCALES for t in cat.texts[loc].values()})
            body = "".join(f"{t}\t{t.upper()}\n" for t in pairs)
            if args.out:
                args.out.parent.mkdir(parents=True, exist_ok=True)
                args.out.write_text(body, encoding="utf-8")
            else:
                sys.stdout.write(body)
            return 0
        if args.command == "list-glyphs":
            lock = load_json(HERE / "fonts.lock.json")
            tokens = load_tokens(args.tokens)
            styles = load_json(HERE / "styles.json")["styles"]
            lines = [
                f"{spec['name']} {cp}\n"
                for spec in style_specs(tokens, styles, lock)
                for cp in required_codepoints(tokens, args.catalogs, spec["upper"])
            ]
            if args.out:
                args.out.parent.mkdir(parents=True, exist_ok=True)
                args.out.write_text("".join(lines), encoding="utf-8")
            else:
                sys.stdout.write("".join(lines))
            return 0
        if args.font_dir is None or args.out is None:
            raise CatalogError("--font-dir and --out are required")
        lock, tokens, specs, digest = collect(args)
        expected = [f"pb_font_{s['name']}.c" for s in specs] + [REGISTRY_HEADER, REGISTRY_SOURCE]

        if args.command == "generate":
            if args.work is None:
                raise CatalogError("--work is required for generate")
            node = find_node(lock["node"])
            exe = ensure_converter(args.work, node, lock["lv_font_conv"])
            args.out.mkdir(parents=True, exist_ok=True)
            for spec in specs:
                ranges = to_ranges(required_codepoints(tokens, args.catalogs, spec["upper"]))
                convert(node, exe, args.font_dir, spec, ranges, args.out)
            header, source = render_registry(specs, digest)
            (args.out / REGISTRY_HEADER).write_text(header, encoding="utf-8")
            (args.out / REGISTRY_SOURCE).write_text(source, encoding="utf-8")
            manifest = {
                "inputs": digest,
                "outputs": {n: sha256_file(args.out / n) for n in expected},
            }
            (args.out / MANIFEST).write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
            print(f"fonts: generated {len(specs)} styles in {args.out}")
            return 0

        manifest_path = args.out / MANIFEST
        if not manifest_path.is_file():
            raise CatalogError(f"{MANIFEST} missing")
        manifest = load_json(manifest_path)
        if manifest["inputs"] != digest:
            raise CatalogError("generated fonts are stale (inputs changed)")
        for name in expected:
            path = args.out / name
            if not path.is_file():
                raise CatalogError(f"{name} missing")
            if sha256_file(path) != manifest["outputs"].get(name):
                raise CatalogError(f"{name} altered")
        # Host evidence for the font-asset size budget (NFR-12 / T-26). Firmware flash size and
        # heap are NOT RUN here.
        sizes = {n: (args.out / n).stat().st_size for n in expected if n.endswith(".c")}
        for name, size in sorted(sizes.items()):
            print(f"fonts: size {name} {size} bytes")
        print(f"fonts: size total {sum(sizes.values())} bytes in {len(sizes)} generated fonts")
        print("fonts: OK generated fonts current")
        return 0
    except (CatalogError, subprocess.CalledProcessError) as err:
        print(f"fonts: FAIL {err}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
