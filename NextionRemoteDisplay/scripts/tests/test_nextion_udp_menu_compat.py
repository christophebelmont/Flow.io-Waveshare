#!/usr/bin/env python3
"""Check UART + UDP Nextion menu behavior and wire contract."""
from pathlib import Path
import re
ROOT = Path(__file__).resolve().parents[2]
def src(p): return (ROOT / p).read_text(encoding="utf-8")
driver = src("src/Modules/HMIModule/Drivers/NextionDriver.cpp")
client = src("src/Modules/FlowConnectDisplay/FlowConnectDisplayUdpClientModule/FlowConnectDisplayUdpClientModule.cpp")
protocol = src("../shared/hmi/HmiWireTypes.h")
protocol_api = src("../shared/hmi/HmiUdpProtocol.h")
assert '#include "HmiWireTypes.h"' in protocol_api
models = src("src/Modules/HMIModule/ConfigMenuModel.h")
config = src("../platformio.ini")
assert 'strcmp(displayVersion_, "7.0.0") == 0' in driver
assert "identityDetected_" in driver
assert "parseNextionConnectResponse(response, detected)" in driver
assert "detectDisplayIdentity()" in driver
assert "NX4832K035" in driver
assert "HmiCommandId::HomeOperatingModeCycle" in driver
assert "HmiCommandId::HomeWinterModeSelect" in driver
for condition in ("view.canHome", "view.canBack", "view.canValidate", "canPrev", "canNext"):
    assert f"threeDMenu || {condition}" in driver, condition
for button in ("bHome", "bBack", "bValid", "bPrev", "bNext"):
    assert f'tsw {button},%u' in driver, button
assert "TFT_FIRMW=" in config and "6.0.0" in config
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
assert 'if (!scrollMenu && !threeDMenu) (void)sendCmdFmt_("%s.bco=%u", rowButtonObj, 64520U)' in driver
assert 'if (!scrollMenu && !threeDMenu) (void)sendCmdFmt_("%s.bco=%u", rowButtonObj, 64520U)' in driver
assert driver.count('"vaCfgEdit.val=%u"') == 2
assert driver.count('const bool fullRowMenu =') == 2
assert 'view.mode == ConfigMenuMode::Edit && row.valueVisible && row.editable' in driver
assert 'leftTouchable = false; // prevent duplicate events under the hotspot' in driver
assert 'readNumber_("pTrack.pic", pictureId, cfg_.displayVersionReadTimeoutMs)' in driver
assert 'isConfigPage() && !isAlarmPage() && !sleeping_' in driver
assert 'if (!scrollMenu) (void)setConfigVisibility_(3U, "bPrev", threeDMenu || canPrev);' in driver
assert 'if (!scrollMenu) (void)setConfigVisibility_(4U, "bNext", threeDMenu || canNext);' in driver
assert 'if (scrollMenu) {\n        (void)sendCmd_("click mDrawScroll,0");' in driver
assert 'if (!isAlarmPage() && !scrollMenu)' in driver
assert 'if (scrollMenu && !row.valueVisible)' in driver
assert 'NextionScrollMenuCapability::isCandidate' in driver
print("PASS: full-row TFT 7.0.0 touch, editor delegation and legacy 6.0.0 fallback")
print("PASS: UDP v7, TFT 6.0.0 and 7.0.0, 5 controls, context restore, 6 rows")
