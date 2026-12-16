"""Generator, validation and negative tests for the i18n catalogs (bootstrap)."""

from __future__ import annotations

import json
import unittest

from support import CATALOGS, TOKENS, I18N_TOOL, LOCALES, TempCatalogs, run_tool


class Positive(TempCatalogs):
    def test_real_catalogs_generate_and_check(self):
        self.assertEqual(self.generate().returncode, 0)
        self.assertEqual(self.check().returncode, 0)
        names = sorted(p.name for p in self.out.iterdir())
        self.assertEqual(
            names, ["design_tokens.gen.h", "i18n_catalog.gen.cpp", "i18n_catalog.gen.h"]
        )

    def test_output_is_deterministic_across_clean_dirs(self):
        self.generate()
        first = {p.name: p.read_bytes() for p in self.out.iterdir()}
        other = self.tmp / "out2"
        run_tool(I18N_TOOL, "generate", "--catalogs", str(self.catalogs), "--tokens", str(TOKENS), "--out", str(other))
        second = {p.name: p.read_bytes() for p in other.iterdir()}
        self.assertEqual(first, second)

    def test_tokens_are_typed_constants(self):
        self.generate()
        text = (self.out / "design_tokens.gen.h").read_text(encoding="utf-8")
        self.assertIn("kColorTeamAContent = 0x7C3AED;", text)
        self.assertIn("kSizeMinusRemoteW = 128;", text)
        self.assertIn("kMotionHold = 900;", text)
        self.assertIn("kFontBodySize = 19;", text)
        self.assertIn("kSettingsOptionsDimAfterSec = {15, 30, 60, 120};", text)
        self.assertIn("kDefaultsLowBatteryPercent = 15;", text)
        self.assertIn("kDisplayDimScrimOpacity = 0.72;", text)


class Negative(TempCatalogs):
    def test_deleted_key(self):
        self.edit("en", lambda t: t.replace('  "team.b": "Team B",\n', ""))
        self.assertFails(self.generate(), "en: missing keys")

    def test_extra_key(self):
        self.edit("pt-BR", lambda t: t.replace('{\n', '{\n  "team.extra": "Extra",\n', 1))
        self.assertFails(self.generate(), "pt-BR: extra keys")

    def test_duplicate_key(self):
        self.edit("es-ES", lambda t: t.replace('{\n', '{\n  "team.a": "Otra",\n', 1))
        self.assertFails(self.generate(), "duplicate key 'team.a'")

    def test_empty_value(self):
        self.edit("en", lambda t: t.replace('"Team A"', '"  "'))
        self.assertFails(self.generate(), "en:team.a: empty value")

    def test_mismatched_placeholder(self):
        self.edit("en", lambda t: t.replace("Add point: {team}", "Add point: {name}"))
        self.assertFails(self.generate(), "en:action.add_team: placeholders")

    def test_malformed_braces(self):
        self.edit("en", lambda t: t.replace("Add point: {team}", "Add point: {team"))
        self.assertFails(self.generate(), "malformed placeholder braces")

    def test_malformed_utf8(self):
        (self.catalogs / "en.json").write_bytes(b'{"team.a": "Team \xff"}')
        self.assertFails(self.generate(), "invalid UTF-8")

    def test_malformed_json(self):
        self.edit("en", lambda t: t.rstrip().rstrip("}"))
        self.assertFails(self.generate(), "malformed JSON")

    def test_lone_surrogate_escape(self):
        self.edit("en", lambda t: t.replace('"Team A"', '"Team \\ud800"'))
        self.assertFails(self.generate(), "lone surrogate")

    def test_not_nfc(self):
        self.edit("es-ES", lambda t: t.replace("Pareja A", "Pareja Aé"))
        self.assertFails(self.generate(), "not NFC")

    def test_unsupported_glyph(self):
        self.edit("en", lambda t: t.replace('"Team A"', '"Team 漢"'))
        self.assertFails(self.generate(), "unsupported glyph U+6F22")

    def test_glyph_unsupported_after_uppercasing(self):
        # U+00B5 is in range but upper-cases to a Greek capital that is not.
        self.edit("en", lambda t: t.replace('"Team A"', '"Team µ"'))
        self.assertFails(self.generate(), "unsupported glyph U+039C")

    def test_altered_generated_asset(self):
        self.generate()
        path = self.out / "i18n_catalog.gen.cpp"
        path.write_text(path.read_text(encoding="utf-8").replace("Team A", "Team Z"), encoding="utf-8")
        self.assertFails(self.check(), "i18n_catalog.gen.cpp altered or stale")

    def test_missing_generated_asset(self):
        self.generate()
        (self.out / "design_tokens.gen.h").unlink()
        self.assertFails(self.check(), "design_tokens.gen.h missing")

    def test_stale_generated_asset_after_catalog_edit(self):
        self.generate()
        self.edit("en", lambda t: t.replace('"Team A"', '"Squad A"'))
        self.assertFails(self.check(), "altered or stale")

    def test_missing_catalog_file(self):
        (self.catalogs / "pt-BR.json").unlink()
        self.assertFails(self.generate(), "missing catalog pt-BR.json")


class Inputs(unittest.TestCase):
    def test_real_catalogs_have_149_keys_each(self):
        for locale in LOCALES:
            data = json.loads((CATALOGS / f"{locale}.json").read_text(encoding="utf-8"))
            self.assertEqual(len(data), 149, locale)


if __name__ == "__main__":
    unittest.main()
