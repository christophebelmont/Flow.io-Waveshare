#!/usr/bin/env python3
"""Check UART + UDP Nextion menu behavior and wire contract."""
from pathlib import Path
import configparser
import re
ROOT = Path(__file__).resolve().parents[2]
def src(p): return (ROOT / p).read_text(encoding="utf-8")
driver = src("src/Modules/HMIModule/Drivers/NextionDriver.cpp")
client = src("src/Modules/FlowConnectDisplay/FlowConnectDisplayUdpClientModule/FlowConnectDisplayUdpClientModule.cpp")
protocol = src("../shared/hmi/HmiWireTypes.h")
protocol_api = src("../shared/hmi/HmiUdpProtocol.h")
assert '#include "HmiWireTypes.h"' in protocol_api
models = src("src/Modules/HMIModule/ConfigMenuModel.h")
config = configparser.ConfigParser(interpolation=None)
config.read(ROOT.parent / "platformio.ini", encoding="utf-8")
assert 'strcmp(displayVersion_, "7.0.0") == 0' in driver
assert "identityDetected_" in driver
assert "parseNextionConnectResponse(response, detected)" in driver
assert "detectDisplayIdentity()" in driver
assert "NX4832K035" in driver
assert "HmiCommandId::HomeOperatingModeCycle" in driver
assert "HmiCommandId::HomeWinterModeSelect" in driver
assert "threeDMenu || view.canHome" in driver
for button in ("bBack", "bValid", "bPrev", "bNext"):
    assert f'vis {button},' not in driver, button
    assert not re.search(r'setConfigVisibility_\([^\n]*"' + button + r'"', driver), button
for button in ("bBack", "bValid"):
    assert f'tsw {button},' not in driver, button
for button in ("bHome", "bPrev", "bNext"):
    assert f'tsw {button},%u' in driver, button
for environment in ("Flowio-waveshare-esp32-s3", "NextionRemoteDisplay"):
    flags = config[f"env:{environment}"]["build_flags"]
    assert "-D TFT_FIRMW=${common.nextion_firmware_version}" in flags
assert config["common"]["nextion_firmware_version"].strip("\'\"") == "7.0.0"
assert "const bool restoreContext = contextRef != 0U" in driver
assert "out.type = HmiEventType::ConfigEnter;" in driver
assert "out.contextRef = contextRef;" in driver
assert "return emitted || restoreContext;" in driver
assert "HMI_UDP_VERSION = 7;" in protocol
assert "HMI_UDP_PORT = 42110;" in protocol
assert "HMI_UDP_MAX_PACKET = 512;" in protocol
assert "HMI_UDP_CONFIG_SNAPSHOT_ROWS = 6;" in protocol
assert "ConfigViewSnapshot = 34" in protocol
assert "RowsPerPage = 6;" in models
assert "configView_.contextRef = p->contextRef;" in client
assert "HmiUdpMsgType::ConfigViewSnapshot" in client
assert "nextion_.renderConfigMenu(configView_)" in client
assert "hmiUdpEventToPayload(event, payload)" in client
assert "queueReliablePacket_(HmiUdpMsgType::HmiEvent" in client
assert "ConfigMenuPaths_Generated" not in driver
assert "cfg_tree_aliases" not in driver
assert "network/modbus-tcp/502" not in client
# The 3.5-inch 7.0.0 menu uses invisible row hotspots: never attempt
# to paint a native bco on them. Keep the 6.0.0 legacy arrow code path.
assert driver.count("row.valueVisible && (row.canEdit || row.canEnter)") == 2
assert 'if (!threeDMenu) (void)sendCmdFmt_("%s.bco=%u", rowButtonObj, 64520U)' in driver
assert 'if (!threeDMenu) (void)sendCmdFmt_("%s.bco=%u", rowButtonObj, 64520U)' in driver
assert driver.count('"vaCfgEdit.val=%u"') == 2
assert driver.count('const bool fullRowMenu =') == 2
assert 'view.mode == ConfigMenuMode::Edit && row.valueVisible && row.editable' in driver
assert 'leftTouchable = false; // prevent duplicate events under the hotspot' in driver
print("PASS: full-row TFT 7.0.0 touch, editor delegation and legacy 6.0.0 fallback")
print("PASS: UDP v7, TFT 6.0.0 and 7.0.0, 5 controls, context restore, 6 rows")
