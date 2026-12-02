#!/usr/bin/env python3
"""Regression: the Web and all Nextion panels share hidden ConfigStore paths."""
import json
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


class SharedHiddenExpanderTests(unittest.TestCase):
    def test_single_metadata_source(self):
        meta = json.loads(read("src/Modules/IOModule/text/cfgmods.fr.json"))["meta"]
        self.assertEqual(
            meta["cfg_tree_hidden_branches"],
            ["io/drivers/expander02", "io/drivers/expander03"],
        )

    def test_web_consumes_hidden_metadata(self):
        js = read("data/webinterface/app.js")
        self.assertIn("normalized.meta.cfg_tree_hidden_branches", js)
        self.assertIn("cfgTreeHiddenBranches.some", js)
        self.assertNotIn("expander0[23]", js)

    def test_hmi_generator_consumes_same_metadata(self):
        generator = read("scripts/generate_hmi_config_paths.py")
        paths = read("src/Modules/HMIModule/ConfigMenuPaths.h")
        model = read("src/Modules/HMIModule/ConfigMenuModel.cpp")
        self.assertIn('meta.get("cfg_tree_hidden_branches", [])', generator)
        self.assertIn('kHiddenBranches[]', generator)
        self.assertIn('HmiConfigPaths::isHidden(child)', model)
        self.assertIn('HmiConfigPaths::isHidden(modules[i])', model)
        self.assertIn('HmiConfigPaths::isHidden(store)', model)
        self.assertIn('pathHasPrefix(path, hidden)', paths)
        self.assertNotIn('"expander02"', model)
        self.assertNotIn('"expander03"', model)


if __name__ == "__main__":
    unittest.main()
