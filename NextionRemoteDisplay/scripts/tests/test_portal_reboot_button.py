#!/usr/bin/env python3
"""Remote Display reboot control lives in the existing status band."""
from html.parser import HTMLParser
from pathlib import Path
import shutil
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[3]
REMOTE = ROOT / "NextionRemoteDisplay"
HTML = (REMOTE / "data/webinterface/light.html").read_text(encoding="utf-8")
CSS = (REMOTE / "data/webinterface/light.css").read_text(encoding="utf-8")
JS = (REMOTE / "data/webinterface/light.js").read_text(encoding="utf-8")
CPP = (REMOTE / "src/Modules/Network/WifiProvisioningModule/WifiProvisioningModule.cpp").read_text(encoding="utf-8")


class StatusBandParser(HTMLParser):
    def __init__(self):
        super().__init__()
        self.parent_ids = []
        self.status_children = []

    def handle_starttag(self, tag, attrs):
        attributes = dict(attrs)
        ident = attributes.get("id")
        if "status" in self.parent_ids and ident:
            self.status_children.append((ident, tag, attributes))
        # Void tags must not corrupt the HTML nesting stack.
        if tag not in {"meta", "link", "img", "input", "br", "hr"}:
            self.parent_ids.append(ident)

    def handle_endtag(self, tag):
        if self.parent_ids:
            self.parent_ids.pop()


class RemoteDisplayRebootUiTests(unittest.TestCase):
    def test_button_is_inside_status_band_not_header(self):
        parser = StatusBandParser()
        parser.feed(HTML)
        child_ids = [item[0] for item in parser.status_children]
        self.assertIn("statusMessage", child_ids)
        self.assertIn("rebootBtn", child_ids)
        self.assertIn('id="rebootBtn" class="secondary hidden"', HTML)
        self.assertIn('role="status" aria-live="polite"', HTML)
        self.assertIn("#rebootBtn.hidden { display: none; }", CSS)
        self.assertIn("#status { display: flex;", CSS)

    def test_messages_keep_button_and_hide_unhelpful_ready_status(self):
        self.assertIn('$("statusMessage").textContent = text;', JS)
        self.assertNotIn('$("status").textContent = text;', JS)
        self.assertIn('status(""); // The reboot button replaces', JS)
        self.assertIn('$("rebootBtn").classList.toggle("hidden", !ui.isDisplay || flowioOtaEmbedded);', JS)

    def test_restart_is_confirmed_by_new_boot_id(self):
        self.assertIn('$("rebootBtn").addEventListener("click", () => rebootRemoteDisplay());', JS)
        reboot = JS.split("async function rebootRemoteDisplay() {", 1)[1].split(
            "async function loadAll() {", 1
        )[0]
        self.assertIn('window.confirm("Redémarrer le Remote Display ?")', reboot)
        self.assertIn('json("/api/system/reboot", { method: "POST" })', reboot)
        self.assertIn('response.reboot_scheduled !== true', reboot)
        self.assertIn('bootId !== previousBootId', reboot)
        self.assertIn('status("Remote Display redémarré.")', reboot)
        self.assertIn('status("Redémarrage non confirmé.', reboot)
        self.assertIn('button.disabled = false;', reboot)
        self.assertIn('strcmp(path, "/api/system/reboot") == 0', CPP)
        self.assertIn('schedulePortalReboot_(800U);', CPP)

    @unittest.skipUnless(shutil.which("node"), "Node.js not installed")
    def test_javascript_syntax(self):
        subprocess.run(["node", "--check", str(REMOTE / "data/webinterface/light.js")],
                       check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE)


if __name__ == "__main__":
    unittest.main()
