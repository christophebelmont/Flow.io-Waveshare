#!/usr/bin/env python3
"""FlowConnectDisplay lightweight Web token configuration contract.

No ESP32/Nextion hardware required; validates HTML/JS routes, no secret
reflection, persistent ConfigStore writes, and explicit post-save restart.
"""
from pathlib import Path
from html.parser import HTMLParser
import re
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[3]
REMOTE = ROOT / "NextionRemoteDisplay"
HTML = (REMOTE / "data/webinterface/light.html").read_text(encoding="utf-8")
CSS = (REMOTE / "data/webinterface/light.css").read_text(encoding="utf-8")
JS = (REMOTE / "data/webinterface/light.js").read_text(encoding="utf-8")
CPP = (REMOTE / "src/Modules/Network/WifiProvisioningModule/"
       "WifiProvisioningModule.cpp").read_text(encoding="utf-8")
HEADER = (REMOTE / "src/Modules/Network/WifiProvisioningModule/"
          "WifiProvisioningModule.h").read_text(encoding="utf-8")
CONFIG = (REMOTE / "src/Modules/FlowConnectDisplay/"
          "FlowConnectDisplayUdpClientModule/FlowConnectDisplayUdpClientModule.h").read_text(encoding="utf-8")
CLIENT = (REMOTE / "src/Modules/FlowConnectDisplay/"
          "FlowConnectDisplayUdpClientModule/FlowConnectDisplayUdpClientModule.cpp").read_text(encoding="utf-8")
SERVER = (ROOT / "src/Modules/Network/HmiUdpServerModule/HmiUdpServerModule.cpp").read_text(encoding="utf-8")
ASSETS = (REMOTE / "scripts/generate_portal_assets.py").read_text(encoding="utf-8")

class Inputs(HTMLParser):
    def __init__(self):
        super().__init__()
        self.tags = {}
    def handle_starttag(self, tag, attrs):
        d = dict(attrs)
        if "id" in d:
            self.tags[d["id"]] = (tag, d)

fields = Inputs()
fields.feed(HTML)
# Official Flow.io waves are bundled by the existing portal generator and
# visible only on the RemoteDisplay profile, not in OTA embed mode.
assert fields.tags["brandLogo"][0] == "span"
assert fields.tags["brandLogo"][1]["aria-hidden"] == "true"
assert 'src="/webinterface/logo-flowio.png"' in HTML
assert 'id="brandName"' in HTML, "keep the dynamic Remote Display title"
profile = (REMOTE / "src/Profiles/FlowConnectDisplay/FlowConnectDisplayProfile.cpp").read_text(encoding="utf-8")
assert '"Remote Display"' in profile
assert '"flow-connect-display"' in profile, "keep legacy mDNS name for compatibility"
assert 'const name = isDisplay ? "Remote Display"' in JS
assert 'product === "Flow Connect Display"' in JS
assert 'product === "RemoteDisplay"' in JS
assert 'product === "Remote Display"' in JS
assert '"product_name\\":\\"Remote Display' in CPP

assert 'brand-logo-viewport' in CSS and '.brand-logo' in CSS
assert '$("brandLogo").classList.toggle("hidden", !ui.isDisplay)' in JS
assert '(project_dir.parent / "data" / "webinterface" / filename' in ASSETS
assert '("logo-flowio.png", "kFlowIoLogo")' in ASSETS
assert '"/webinterface/logo-flowio.png", "image/png", kFlowIoLogo' in ASSETS
assert 'strcmp(path, "/webinterface/logo-flowio.png") == 0' in CPP
assert 'sendEmbeddedAsset_(client, "/webinterface/logo-flowio.png")' in CPP
assert (ROOT / "data/webinterface/logo-flowio.png").is_file()
assert fields.tags["udpTokenBox"][0] == "section"
assert fields.tags["udpToken"][1]["type"] == "password"
assert fields.tags["udpToken"][1]["maxlength"] == "32"
assert fields.tags["udpToken"][1]["autocomplete"] == "new-password"
assert fields.tags["udpTokenShow"][1]["type"] == "checkbox"
assert fields.tags["udpTokenSave"][0] == "button"
assert fields.tags["udpTokenClear"][0] == "button"
assert 'id="udpTokenStatus"' in HTML
assert "fcd/udp/token" not in HTML, "show only Flow.io pairing location to users"
assert "#udpTokenStatus" in CSS
assert '$("udpTokenBox").classList.toggle("hidden", !ui.isDisplay);' in JS
assert 'if (flowioOtaEmbedded)' in JS, "OTA iframe stays isolated from config form"
assert 'if (ui.isDisplay) await loadUdpTokenStatus();' in JS

assert 'json("/api/fcd/udp/token", { cache: "no-store" })' in JS
assert 'json("/api/fcd/udp/token", {' in JS
assert '"X-Flowio-Token-Update": "1"' in JS
assert 'form(clear ? { clear: "1" } : { token })' in JS
assert 'window.confirm(' in JS, "clearing is deliberate, not accidental"
assert "data.configured" in JS
assert 'token.length > 32' in JS
assert 'type = "password"' in JS

assert '"token", "fcd/udp"' in CONFIG
assert 'ConfigPersistence::Persistent' in CONFIG
assert 'cfgStore.registerVar(tokenVar_)' in CLIENT
assert 'hmiUdpTokenCrc(cfgData_.token)' in CLIENT
assert 'tokenAccepted_' in SERVER
assert 'if (cfgData_.token[0] == \'\\0\') return true;' in SERVER

assert 'strcmp(portalPath_, "/api/fcd/udp/token") == 0' in CPP
assert 'tokenUpdateHeader' in CPP
assert 'token_update_header_required' in CPP
assert 'readRequestBody_(client, contentLen, portalBody_' in CPP
assert 'if ((isGet || isHead) && strcmp(path, "/api/fcd/udp/token") == 0)' in CPP
assert 'sendUdpTokenStatusJson_(WiFiClient& client)' in CPP
assert 'saveUdpToken_(WiFiClient& client, const char* body)' in CPP
assert 'toJsonModule("fcd/udp", values, sizeof(values), nullptr, false)' in CPP
assert '"configured"' not in CPP[CPP.index('void WifiProvisioningModule::sendWifiConfigJson_('):
                                CPP.index('void WifiProvisioningModule::sendUdpTokenStatusJson_(')]
assert 'const char* token = doc["token"] | "";' in CPP
# The response encodes a boolean, never the token content.
get_block = CPP[CPP.index("void WifiProvisioningModule::sendUdpTokenStatusJson_("):
                CPP.index("void WifiProvisioningModule::saveUdpToken_(")]
assert 'token[0] ?' in get_block
assert 'sendJson_(client, "200 OK",' in get_block
assert 'snprintf(' not in get_block

post_block = CPP[CPP.index("void WifiProvisioningModule::saveUdpToken_("):
                 CPP.index("void WifiProvisioningModule::sendApStatusJson_(")]
assert 'getQueryParam_(body, "token", token, sizeof(token))' in post_block
assert 'getQueryParam_(body, "clear", clearText, sizeof(clearText))' in post_block
assert 'invalid_token_characters' in post_block
assert 'jsonEscape_(token, escaped, sizeof(escaped))' in post_block
assert 'cfgStore_->applyJson(patch)' in post_block
assert 'schedulePortalReboot_(1500U)' in post_block
assert 'LOGI("Remote Display UDP pairing token updated' in post_block
assert '"%s", token' not in post_block, "never log the plaintext token"
assert 'void sendUdpTokenStatusJson_' in HEADER
assert 'void saveUdpToken_' in HEADER
assert '("light.html", "kLightHtml")' in ASSETS

if shutil.which("node"):
    subprocess.run(["node", "--check", str(REMOTE / "data/webinterface/light.js")],
                   check=True)
print("PASS: masked pairing token UI, ConfigStore NVS persistence, no secret reflection")
print("PASS: explicit clear, CSRF-resistant request header, reboot and existing UDP CRC")
