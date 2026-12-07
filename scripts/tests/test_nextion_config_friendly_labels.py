#!/usr/bin/env python3
"""Nextion UDP token docs and motion input display-name regressions.

Run: python3 -m unittest scripts.tests.test_nextion_config_friendly_labels
This tests only presentation: NVS and selected IoIds must remain unchanged.
"""
import json
from pathlib import Path
import shutil
import subprocess
import textwrap
import unittest

ROOT = Path(__file__).resolve().parents[2]

def read(relative_path):
    return (ROOT / relative_path).read_text(encoding="utf-8")


class NextionConfigFriendlyLabelsTest(unittest.TestCase):
    def test_udp_token_labels_resolve_from_correct_translation_namespace(self):
        descriptor = json.loads(read(
            "src/Modules/Network/HmiUdpServerModule/text/cfgdocs.fr.json"
        ))["docs"]["hmi/nextion/token"]
        self.assertEqual(descriptor["label_t"], "cfgdocs.hmi.nextion.token.label")
        self.assertEqual(descriptor["help_t"], "cfgdocs.hmi.nextion.token.help")
        for locale in ("fr", "en"):
            with self.subTest(locale=locale):
                translations = json.loads(read(
                    f"src/Modules/Network/HmiUdpServerModule/text/i18n.{locale}.json"
                ))["translations"]
                for key in ("label", "help"):
                    token = descriptor[f"{key}_t"]
                    self.assertIn(token, translations)
                    self.assertTrue(translations[token].strip())
                    self.assertNotEqual(translations[token], token)
        hmi = read("src/Modules/Network/HmiUdpServerModule/HmiUdpServerModule.h")
        self.assertIn(
            'NVS_KEY(NvsKeys::Hmi::FlowConnectUdpToken), "token", "hmi/nextion"', hmi
        )
        self.assertIn("ConfigPersistence::Persistent, sizeof(cfgData_.token)", hmi)

    def test_motion_selector_reads_topology_names_without_changing_io_id(self):
        app = read("data/webinterface/app.js")
        self.assertIn('if (m === \'hmi/nextion\' || m === \'tft/s3\') {\n          await loadNextionMotionInputNames();', app)
        self.assertIn("const topology = await fetchIoTopology(true);", app)
        self.assertIn("String(slot.config_name || '').trim()", app)
        self.assertIn("ioId !== 64 + index", app)
        self.assertIn("'digital_in'", app)
        self.assertIn("return dynamicNextionMotionInputOptions(options);", app)
        # Raw option values are never overwritten to keep the true IoId.
        helper = app.split("    function dynamicNextionMotionInputOptions(", 1)[1]
        helper = helper.split("    async function loadNextionMotionInputNames()", 1)[0]
        self.assertIn("Object.assign({}, entry, { label:", helper)
        self.assertNotIn("value: name", helper)

    @unittest.skipUnless(shutil.which("node"), "Node.js not installed")
    def test_friendly_pir_label_and_id_with_node(self):
        script = textwrap.dedent(r"""
            const assert = require('node:assert/strict');
            const fs = require('node:fs');
            const src = fs.readFileSync(process.argv[1], 'utf8');
            const a = src.indexOf('    function dynamicNextionMotionInputOptions(');
            const b = src.indexOf('    async function loadNextionMotionInputNames()', a);
            assert.ok(a >= 0 && b > a);
            const get = new Function(
              'nextionMotionInputNames', 'cfgTreeNodeTextNames',
              src.slice(a, b) + '\nreturn dynamicNextionMotionInputOptions;'
            );
            const fn = get(new Map([[71, 'PIR']]), {'io/input/i02': 'Niveau eau'});
            const source = [
              {value: 66, label: 'io/input/i02 [66]'},
              {value: 71, label: 'io/input/i07 [71]'},
              {value: 75, label: 'io/input/i11 [75]'}
            ];
            const result = fn(source);
            assert.equal(result[0].label, 'Niveau eau (i02)');
            assert.equal(result[1].label, 'PIR (i07)');
            assert.equal(result[1].value, 71);
            assert.equal(result[2].label, 'io/input/i11 [75]');
            assert.equal(source[1].label, 'io/input/i07 [71]', 'source enum is immutable');
        """)
        subprocess.run(["node", "-e", script, str(ROOT / "data/webinterface/app.js")],
                       check=True, cwd=ROOT, capture_output=True, text=True)


if __name__ == "__main__":
    unittest.main()
