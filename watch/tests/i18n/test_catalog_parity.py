"""Production catalogs vs the approved starters and both normative inventories."""

from __future__ import annotations

import json
import re
import unittest

from support import CATALOGS, LOCALES, ROOT, STARTERS


def load(directory, locale):
    return json.loads((directory / f"{locale}.json").read_text(encoding="utf-8"))


def table_rows(markdown: str) -> dict[str, tuple[str, str, str]]:
    """Rows of the `Key | es-ES | en | pt-BR` inventory table."""
    rows = {}
    for line in markdown.splitlines():
        cells = [c.strip() for c in line.strip().strip("|").split(" | ")]
        if len(cells) == 4 and re.fullmatch(r"`[a-zA-Z0-9_.]+`", cells[0]):
            rows[cells[0].strip("`")] = (cells[1], cells[2], cells[3])
    return rows


def inventory(path, heading):
    text = path.read_text(encoding="utf-8")
    start = text.index(heading)
    nxt = text.find("\n### ", start + 1)
    return table_rows(text[start : nxt if nxt != -1 else len(text)])


class Parity(unittest.TestCase):
    def test_production_catalogs_equal_approved_starters(self):
        for locale in LOCALES:
            self.assertEqual(load(CATALOGS, locale), load(STARTERS, locale), locale)

    def test_catalogs_match_architecture_inventory(self):
        rows = inventory(ROOT / "docs/PRDs/ARCHITECTURE.md", "### 18.3 Normative minimum catalog")
        self.assertEqual(len(rows), 149)
        for index, locale in enumerate(LOCALES):
            catalog = load(CATALOGS, locale)
            self.assertEqual(set(catalog), set(rows), locale)
            for key, cells in rows.items():
                self.assertEqual(catalog[key], cells[index], f"{locale}:{key}")

    def test_catalogs_match_prd_inventory(self):
        rows = inventory(ROOT / "docs/PRDs/PRD.md", "### 5.6 Language selection and content")
        self.assertEqual(set(load(CATALOGS, "es-ES")), set(rows))
        for index, locale in enumerate(LOCALES):
            catalog = load(CATALOGS, locale)
            for key, cells in rows.items():
                self.assertEqual(catalog[key], cells[index], f"{locale}:{key}")

    def test_approved_dedicated_keys(self):
        for locale in LOCALES:
            keys = set(load(CATALOGS, locale))
            self.assertLessEqual(
                {
                    "settings.percent",
                    "battery.percent",
                    "startup.hardware_error_code",
                    "connection.session_code_title",
                    "connection.session_code_hint",
                    "connection.session_code_enter_hint",
                    "error.wrong_session",
                    "connection.native_instructions",
                    "connection.discovering_native",
                    "connection.native_not_found",
                    "connection.native_available",
                    "settings.mode_automatic",
                    "settings.mode_effective",
                    "feedback.not_sent",
                    "feedback.uncertain",
                    "feedback.sent",
                },
                keys,
            )

    def test_percent_keys_stay_separate_and_no_sound_key(self):
        for locale in LOCALES:
            data = load(CATALOGS, locale)
            self.assertIn("{percent}", data["settings.percent"])
            self.assertIn("{percent}", data["battery.percent"])
            self.assertFalse([k for k in data if "sound" in k], locale)

    def test_spanish_is_canonical_key_order(self):
        order = list(load(CATALOGS, "es-ES"))
        self.assertEqual(order, list(load(STARTERS, "es-ES")))


if __name__ == "__main__":
    unittest.main()
