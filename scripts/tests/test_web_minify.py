#!/usr/bin/env python3
"""The copy of a script written into the filesystem image keeps exactly the same code."""

from __future__ import annotations

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))

from web_minify import minify_js  # noqa: E402

WEB = ROOT / "data" / "webinterface"


class WebMinifyTest(unittest.TestCase):
    def test_minified_copy_keeps_template_literals_and_code(self):
        source = (
            "function f(a) {\n"
            "    // comment line\n"
            "    const url = 'http://x//y'; // trailing comment kept\n"
            "    const t = `first\n"
            "        indented ${a ? `inner\n"
            "            ${ {k: 1}.k }` : ''}\n"
            "    last`;\n"
            "    /* block\n"
            "        kept */\n"
            "\n"
            "    return t;\n"
            "}\n"
        )
        expected = (
            "function f(a) {\n"
            "const url = 'http://x//y'; // trailing comment kept\n"
            "const t = `first\n"
            "        indented ${a ? `inner\n"
            "            ${ {k: 1}.k }` : ''}\n"
            "    last`;\n"
            "/* block\n"
            "        kept */\n"
            "return t;\n"
            "}\n"
        )
        self.assertEqual(minify_js(source), expected)

    def test_minified_application_still_parses(self):
        for name in ("app.js", "app-core.js", "modbus.js", "light.js", "prov.js"):
            minified = minify_js((WEB / name).read_text(encoding="utf-8"))
            with tempfile.NamedTemporaryFile("w", suffix=".js", delete=False, encoding="utf-8") as out:
                out.write(minified)
            result = subprocess.run(["node", "--check", out.name], capture_output=True, text=True)
            Path(out.name).unlink()
            self.assertEqual(result.returncode, 0, f"{name}: {result.stderr}")


if __name__ == "__main__":
    unittest.main()
