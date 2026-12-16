"""hid-v2.json and hid_v2_fixtures.h describe the same four reports."""

from __future__ import annotations

import json
import os
import re
import unittest
from pathlib import Path

ROOT = Path(os.environ.get("PADEL_WATCH_ROOT", Path(__file__).resolve().parents[2]))
SPEC = json.loads((ROOT / "contracts/hid-v2.json").read_text(encoding="utf-8"))
HEADER = (ROOT / "contracts/hid_v2_fixtures.h").read_text(encoding="utf-8")


class Contract(unittest.TestCase):
    def test_header_rows_match_json(self):
        rows = re.findall(
            r"\{Action::(\w+), (0x[0-9A-Fa-f]+), \"(\w+)\", \{([^}]*)\}\}", HEADER
        )
        self.assertEqual(len(rows), 4)
        for (enum, usage, dom, report), action in zip(rows, SPEC["actions"]):
            self.assertEqual(enum, action["cppEnum"])
            self.assertEqual(int(usage, 16), int(action["usage"], 16))
            self.assertEqual(dom, action["domCode"])
            self.assertEqual([int(b, 16) for b in report.split(",")], action["downReport"])

    def test_neutral_and_rules(self):
        self.assertEqual(SPEC["neutralReleaseReport"], [0] * 8)
        self.assertFalse(SPEC["rules"]["businessAckField"])
        self.assertFalse(SPEC["rules"]["globalUndoUMapped"])
        self.assertEqual(SPEC["rules"]["modifiers"], "none")


if __name__ == "__main__":
    unittest.main()
