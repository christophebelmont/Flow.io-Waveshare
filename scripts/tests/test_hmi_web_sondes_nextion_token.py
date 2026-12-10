#!/usr/bin/env python3
"""Regression guards for the HMI ConfigStore tree, persistent Web sondes and UDP pairing token.

Run: python3 -m unittest scripts.tests.test_hmi_web_sondes_nextion_token
These source checks complement the full native hierarchy generator test.
"""
import json
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]

def content(path):
    return (ROOT / path).read_text(encoding="utf-8")

def docs(path):
    return json.loads(content(path))

TREE = "src/Modules/TFTModuleS3/text/cfgmods.fr.json"
UDP_H = "src/Modules/Network/HmiUdpServerModule/HmiUdpServerModule.h"
UDP_CPP = "src/Modules/Network/HmiUdpServerModule/HmiUdpServerModule.cpp"
UDP_DOCS = "src/Modules/Network/HmiUdpServerModule/text/cfgdocs.fr.json"
UDP_MODULES = "src/Modules/Network/HmiUdpServerModule/text/cfgmods.fr.json"
UDP_FR = "src/Modules/Network/HmiUdpServerModule/text/i18n.fr.json"
UDP_EN = "src/Modules/Network/HmiUdpServerModule/text/i18n.en.json"
WEB_CPP = "src/Modules/Network/WebInterfaceModule/WebInterfaceServer.cpp"
WEB_MODS = "src/Modules/Network/WebInterfaceModule/text/cfgmods.fr.json"
WEB_DOCS = "src/Modules/Network/WebInterfaceModule/text/cfgdocs.fr.json"
WEB_FR = "src/Modules/Network/WebInterfaceModule/text/i18n.fr.json"
WEB_EN = "src/Modules/Network/WebInterfaceModule/text/i18n.en.json"


class HmiTreeConfigRegression(unittest.TestCase):
    def test_nextion_transport_visibility_preserves_values(self):
        import subprocess
        hmi = docs("src/Modules/HMIModule/text/cfgdocs.fr.json")["docs"]
        hmi.update(docs(UDP_DOCS)["docs"])
        conditions = {name: hmi["hmi/nextion/" + name]["visible_when"]
                      for name in ("motion_io_id", "token", "sleep_timeout", "home_skin")}
        app = content("data/webinterface/app.js")
        fn = app[app.index("    function configConditionMatches("):
                 app.index("    function configIsBindingPortField(")]
        code = fn + """
const assert = require('node:assert/strict');
const conditions = """ + json.dumps(conditions) + """;
const expected = {
  local: ['motion_io_id', 'sleep_timeout', 'home_skin'],
  remote: ['token', 'sleep_timeout', 'home_skin'],
  none: []
};
for (const [mode, keys] of Object.entries(expected)) {
  assert.deepEqual(Object.keys(conditions).filter(k => configConditionMatches(conditions[k], mode)), keys);
}
assert.equal(configConditionMatches({equals: 1}, '1'), true);
assert.equal(configConditionMatches({not_equals: 0}, '0'), false);
"""
        subprocess.run(["node", "-e", code], check=True)
        self.assertIn("entry.inputEl.dataset.runtimeHidden = hidden ? '1' : '0'", app)
        self.assertIn("entry.inputEl.disabled = hidden", app)

    def test_virtual_hmi_tree_has_web_and_no_empty_nextion_udp(self):
        meta = docs(TREE)["meta"]
        branches = {entry["display"]: entry["children"]
                    for entry in meta["cfg_tree_virtual_branches"]}
        self.assertIn("web", branches["hmi"])
        self.assertIn("nextion", branches["hmi"])
        self.assertNotIn("nextion_udp", branches["hmi"])
        self.assertIn("tft", branches["hmi"])
        self.assertIn("buzzer", branches["hmi"])

        mod = docs(WEB_MODS)["docs"]
        self.assertIn("hmi/web", mod)
        self.assertIn("hmi/web/sondes", mod)

    def test_web_selection_persisted_visible_and_initialised_at_boot(self):
        server = content(WEB_CPP)
        self.assertIn('webSensorSelectionVar_.moduleName = "hmi/web/sondes"', server)
        self.assertIn('webSensorSelectionVar_.jsonName = "runtime_ui_ids"', server)
        self.assertIn('cfg.registerVar(webSensorSelectionVar_);', server)
        self.assertIn('persistentKeyExists(kWebSensorSelectionNvsKey, stored)', server)
        self.assertIn("if (stored && webSensorSelection_[0] != '\\0')", server)
        self.assertIn("if (!count) snprintf(csv, sizeof(csv), \"-\")", server)
        self.assertIn('waveshareLoadDashboardSlotConfig_(cfgStore_, i, slot)', server)
        start = server.split('void WebInterfaceModule::onStart(', 1)[1]
        self.assertLess(start.index('ensureWebSensorSelection_()'),
                        start.index('startLocalRuntime_();'))
        self.assertIn("hmi/web/sondes/runtime_ui_ids", docs(WEB_DOCS)["docs"])
        self.assertIn("cfgmods.hmi.web.sondes.label", docs(WEB_FR)["translations"])
        self.assertIn("cfgmods.hmi.web.sondes.label", docs(WEB_EN)["translations"])

    def test_nextion_sleep_timeout_persisted_before_motion(self):
        header = content("src/Modules/HMIModule/HMIModule.h")
        cpp = content("src/Modules/HMIModule/HMIModule.cpp")
        self.assertIn("uint16_t nextionSleepTimeout = 60U", header)
        self.assertIn('NVS_KEY(NvsKeys::Hmi::NextionSleepTimeout), "sleep_timeout", "hmi/nextion"', header)
        self.assertLess(cpp.index("cfg.registerVar(nextionSleepTimeoutVar_)"),
                        cpp.index("cfg.registerVar(nextionMotionIoIdVar_)"))
        self.assertIn("seconds == 0U || seconds >= 3U", cpp)
        self.assertIn("nextion_.configureSleep(seconds, true, false)", cpp)
        self.assertIn("remoteUdpServer_->sendSleepTimeout(seconds)", cpp)
        self.assertIn("keys.splice(keys.indexOf('motion_io_id'), 0, 'sleep_timeout');", content("data/webinterface/app.js"))
        keys = list(docs("src/Modules/HMIModule/text/cfgdocs.fr.json")["docs"])
        self.assertEqual(keys.index("hmi/nextion/sleep_timeout") + 1,
                         keys.index("hmi/nextion/motion_io_id"))

    def test_motion_input_friendly_names_are_shared_by_nextion_and_tft(self):
        app = content("data/webinterface/app.js")
        self.assertIn("['hmi/nextion', 'tft/s3'].includes", app)
        self.assertIn("m === 'hmi/nextion' || m === 'tft/s3'", app)
        self.assertIn("await loadNextionMotionInputNames();", app)
        self.assertIn("nextionMotionInputNames.get(ioId)", app)
        self.assertIn("name + ' (' + ref + ')'", app)
        self.assertIn("Object.assign({}, entry, { label:", app)
        self.assertEqual(
            docs("src/Modules/HMIModule/text/cfgdocs.fr.json")["docs"]
                ["hmi/nextion/motion_io_id"]["enum_set"],
            docs("src/Modules/TFTModuleS3/text/cfgdocs.fr.json")["docs"]
                ["tft/s3/motion_io_id"]["enum_set"],
        )

    def test_nextion_udp_token_uses_exact_same_nvs_key_and_buffer(self):
        header = content(UDP_H)
        cpp = content(UDP_CPP)
        self.assertIn('NVS_KEY(NvsKeys::Hmi::FlowConnectUdpToken), "token", "hmi/nextion"', header)
        self.assertIn("ConfigPersistence::Persistent, sizeof(cfgData_.token)", header)
        self.assertIn('cfg.registerVar(tokenVar_);', cpp)
        self.assertIn("cfgData_.token", header)
        self.assertIn("cfgData_.token", cpp)
        self.assertNotIn('"hmi/nextion_udp"', header)
        # One registered descriptor, no copy/move of token contents or storage keys.
        self.assertEqual(header.count("FlowConnectUdpToken"), 1)
        self.assertEqual(cpp.count("cfg.registerVar(tokenVar_)"), 1)

    def test_only_one_nextion_token_field_and_translations(self):
        self.assertIn("hmi/nextion/token", docs(UDP_DOCS)["docs"])
        self.assertNotIn("hmi/nextion_udp/token", docs(UDP_DOCS)["docs"])
        self.assertNotIn("hmi/nextion_udp", docs(UDP_MODULES)["docs"])
        for locale in (UDP_FR, UDP_EN):
            mapping = docs(locale)["translations"]
            self.assertIn("cfgdocs.hmi.nextion.token.label", mapping)
            self.assertIn("cfgdocs.hmi.nextion.token.help", mapping)
            self.assertFalse(any("nextion_udp" in key for key in mapping))
        self.assertIn("hmi/nextion", docs("src/Modules/HMIModule/text/cfgmods.fr.json")["docs"])


if __name__ == "__main__":
    unittest.main()
