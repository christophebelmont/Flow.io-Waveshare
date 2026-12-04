"""Regression tests for the Origin heater edit (no build or publish)."""
import unittest
import tomllib
from pathlib import Path
from fix_origin_heater_hmi import patch_page

SOURCE = Path(__file__).resolve().parents[1] / "tests/NX8048P050_011/7.0.0/source/pages"

class HeaterPatchTest(unittest.TestCase):
    def test_published_source(self):
        events = (SOURCE / "pageHome.nx").read_text(encoding="utf-8")
        layout = (SOURCE / "pageHome.page.toml").read_text(encoding="utf-8")
        updated_events, updated_layout = patch_page(events, layout)
        old = tomllib.loads(layout)
        expected = next(c for c in old["component"] if c["name"] == "btHeater")
        expected.pop("sendkey", None)
        self.assertEqual(tomllib.loads(updated_layout), old)
        self.assertEqual(updated_events, events)
        self.assertEqual(patch_page(updated_events, updated_layout),
                         (updated_events, updated_layout))

if __name__ == "__main__":
    unittest.main()
