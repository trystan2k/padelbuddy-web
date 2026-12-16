"""Load and validate the watch UTF-8 JSON catalogs.

Spanish (es-ES) is the canonical key set and the runtime fallback. Every check here
fails the build; nothing is repaired silently.
"""

from __future__ import annotations

import json
import re
import unicodedata
from dataclasses import dataclass
from pathlib import Path

LOCALES = ("es-ES", "en", "pt-BR")
CANONICAL = "es-ES"

KEY_RE = re.compile(r"^[a-z][A-Za-z0-9_]*(\.[A-Za-z][A-Za-z0-9_]*)+$")
PLACEHOLDER_RE = re.compile(r"\{([a-z][a-z0-9_]*)\}")


class CatalogError(Exception):
    """A catalog or token input violates the contract."""


def _no_duplicates(pairs: list[tuple[str, object]]) -> dict[str, object]:
    out: dict[str, object] = {}
    for key, value in pairs:
        if key in out:
            raise CatalogError(f"duplicate key {key!r}")
        out[key] = value
    return out


def parse_ranges(specs: list[str]) -> list[tuple[int, int]]:
    """Parse design-token glyph ranges such as ``U+0020-007E`` or ``U+2013``."""
    ranges = []
    for spec in specs:
        match = re.fullmatch(r"U\+([0-9A-Fa-f]{4,6})(?:-([0-9A-Fa-f]{4,6}))?", spec)
        if not match:
            raise CatalogError(f"bad glyph range {spec!r}")
        low = int(match.group(1), 16)
        high = int(match.group(2), 16) if match.group(2) else low
        ranges.append((low, high))
    return ranges


def in_ranges(codepoint: int, ranges: list[tuple[int, int]]) -> bool:
    return any(low <= codepoint <= high for low, high in ranges)


def load_tokens(path: Path) -> dict:
    try:
        return json.loads(path.read_bytes().decode("utf-8"), object_pairs_hook=_no_duplicates)
    except (ValueError, CatalogError) as err:
        raise CatalogError(f"{path.name}: {err}") from err


def glyph_ranges(tokens: dict) -> list[tuple[int, int]]:
    return parse_ranges(tokens["font"]["glyphRanges"])


def placeholders(text: str) -> frozenset[str]:
    return frozenset(PLACEHOLDER_RE.findall(text))


def _load_one(path: Path) -> dict[str, str]:
    try:
        text = path.read_bytes().decode("utf-8")  # strict: malformed UTF-8 is an error
    except UnicodeDecodeError as err:
        raise CatalogError(f"{path.name}: invalid UTF-8 ({err})") from err
    if text.startswith("﻿"):
        raise CatalogError(f"{path.name}: byte-order mark not allowed")
    try:
        data = json.loads(text, object_pairs_hook=_no_duplicates)
    except json.JSONDecodeError as err:
        raise CatalogError(f"{path.name}: malformed JSON ({err})") from err
    except CatalogError as err:
        raise CatalogError(f"{path.name}: {err}") from err
    if not isinstance(data, dict):
        raise CatalogError(f"{path.name}: top level must be an object")
    return data


@dataclass(frozen=True)
class Catalogs:
    # locale -> key -> text; key order follows the canonical (es-ES) file
    texts: dict[str, dict[str, str]]
    keys: tuple[str, ...]
    key_placeholders: dict[str, tuple[str, ...]]


def load_catalogs(directory: Path, tokens: dict) -> Catalogs:
    ranges = glyph_ranges(tokens)
    raw = {}
    for locale in LOCALES:
        path = directory / f"{locale}.json"
        if not path.is_file():
            raise CatalogError(f"missing catalog {path.name}")
        raw[locale] = _load_one(path)

    canonical = raw[CANONICAL]
    for locale in LOCALES:
        diff_missing = sorted(set(canonical) - set(raw[locale]))
        diff_extra = sorted(set(raw[locale]) - set(canonical))
        if diff_missing:
            raise CatalogError(f"{locale}: missing keys {diff_missing}")
        if diff_extra:
            raise CatalogError(f"{locale}: extra keys {diff_extra}")

    errors = []
    for key in canonical:
        if not KEY_RE.match(key):
            errors.append(f"bad key name {key!r}")
    for locale in LOCALES:
        for key, value in raw[locale].items():
            where = f"{locale}:{key}"
            if not isinstance(value, str):
                errors.append(f"{where}: value must be a string")
                continue
            if not value.strip():
                errors.append(f"{where}: empty value")
                continue
            try:
                value.encode("utf-8")
            except UnicodeEncodeError:
                errors.append(f"{where}: invalid text (lone surrogate)")
                continue
            if not unicodedata.is_normalized("NFC", value):
                errors.append(f"{where}: not NFC")
            if any(ord(c) < 0x20 or ord(c) == 0x7F for c in value):
                errors.append(f"{where}: control character")
            leftover = PLACEHOLDER_RE.sub("", value)
            if "{" in leftover or "}" in leftover:
                errors.append(f"{where}: malformed placeholder braces in {value!r}")
            if placeholders(value) != placeholders(canonical[key]):
                errors.append(
                    f"{where}: placeholders {sorted(placeholders(value))} "
                    f"!= {sorted(placeholders(canonical[key]))}"
                )
            for char in sorted(set(value) | set(value.upper())):
                if not in_ranges(ord(char), ranges):
                    errors.append(f"{where}: unsupported glyph U+{ord(char):04X} {char!r}")
    if errors:
        raise CatalogError("; ".join(errors))

    return Catalogs(
        texts=raw,
        keys=tuple(canonical),
        key_placeholders={k: tuple(sorted(placeholders(canonical[k]))) for k in canonical},
    )
