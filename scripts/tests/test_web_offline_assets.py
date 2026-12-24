#!/usr/bin/env python3
"""The web interface must work without Internet access.

* No page, style sheet or script of data/webinterface needs another host.
  The only address allowed is the Google Fonts copy of the icon font, used by
  app-core.js only when flow.io itself could not send msr.woff2.
* Every icon name the interface or the firmware uses is in the icon font
  served by the ESP32 (scripts/build_web_icon_font.py rebuilds it).
* The copy of a script written into the filesystem image keeps exactly the
  same code.
"""

from __future__ import annotations

import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))

from web_icon_names import all_font_names, subset_names, used_icon_names  # noqa: E402
from web_minify import minify_js  # noqa: E402

WEB = ROOT / "data" / "webinterface"
# The SVG namespace is an identifier written in inline drawings, never fetched.
NOT_FETCHED = ("http://www.w3.org/2000/svg", "http://www.w3.org/1999/xlink")
ICON_FONT_FALLBACK = ("data/webinterface/app-core.js",
                      "https://fonts.googleapis.com/icon?family=Material+Symbols+Rounded&display=block")


class WebOfflineAssetsTest(unittest.TestCase):
    def test_no_asset_comes_from_another_host(self):
        offenders = []
        for path in sorted(WEB.rglob("*")):
            if path.suffix not in (".html", ".js", ".css"):
                continue
            text = path.read_text(encoding="utf-8")
            for url in re.findall(r"https?://[^\s\"'`)<>]+", text):
                if url.startswith(NOT_FETCHED):
                    continue
                if (path.relative_to(ROOT).as_posix(), url) != ICON_FONT_FALLBACK:
                    offenders.append(f"{path.relative_to(ROOT)}: {url}")
        self.assertEqual(offenders, [], "the web interface must not depend on Internet")

    def test_icon_font_has_every_icon_used(self):
        missing = sorted(set(used_icon_names(all_font_names())) - set(subset_names()))
        self.assertEqual(missing, [], "run scripts/build_web_icon_font.py to add these icons")
        self.assertTrue((WEB / "msr.woff2").is_file())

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
