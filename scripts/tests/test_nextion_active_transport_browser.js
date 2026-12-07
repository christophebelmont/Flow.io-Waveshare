/* No-hardware regression: one Nextion, chosen by its detected UART model. */
'use strict';
const fs = require('node:fs');
const vm = require('node:vm');
const assert = require('node:assert/strict');
const path = require('node:path');
const root = path.resolve(__dirname, '../..');
const app = fs.readFileSync(path.join(root, 'data/webinterface/app.js'), 'utf8');
const remote = fs.readFileSync(path.join(root, 'NextionRemoteDisplay/data/webinterface/light.js'), 'utf8');
const firmware = fs.readFileSync(path.join(root, 'src/Modules/Network/FirmwareUpdateModule/FirmwareUpdateModule.cpp'), 'utf8');
const ui = fs.readFileSync(path.join(root, 'src/Modules/Network/WebInterfaceModule/WebInterfaceServer.cpp'), 'utf8');
const udp = fs.readFileSync(path.join(root, 'shared/hmi/HmiWireTypes.h'), 'utf8');

function between(source, a, b) {
  const start = source.indexOf(a);
  assert.notEqual(start, -1, a);
  const end = source.indexOf(b, start);
  assert.notEqual(end, -1, b);
  return source.slice(start, end);
}
const rows = between(app, '    function remoteDisplayReady() {',
  '    function appendUpgradeVersionCell(parent, versionInfo) {');
const compatibleEntry = {
  target: 'nextion',
  endpoint: '/fwupdate/nextion',
  url: 'http://example.test/FlowIO_Nextion_NX8048P070_011-7.0.0.tft',
  version: '7.0.0',
  buildDate: '',
  artifact: {
    path: 'FlowIO_Nextion_NX8048P070_011-7.0.0.tft',
    display_compatibility: 'NX8048P070_011'
  }
};
function buildContext(remoteEnabled, connected, identityKnown, withArtifact=true, ip='192.168.1.25', transport=remoteEnabled ? 'remote' : 'local') {
  const remoteFirmware = {
    version: '0.7.3', target: 'remote-display', kind: 'esp32-firmware',
    route: '/api/system/firmware', path: 'FlowIO_RemoteDisplay_ESP32-0.7.3.bin',
    size: 800000, sha256: 'a'.repeat(64)
  };
  const context = {
    upgradeManifestState: {
      manifest: {artifacts: {'remote-display': [remoteFirmware]}},
      manifestUrl: 'http://updates.example.test/binary/manifest.json',
      nextion: identityKnown
        ? {display_detected: true, compatibility: 'NX8048P070_011'} : {display_detected: false}
    },
    upgradeComponentDefs: [
      {key: 'nextion', subtitle: 'Unknown', title: 'Nextion'},
      {key: 'remote-display', subtitle: 'RemoteDisplay', title: 'RemoteDisplay'}
    ],
    nextionBootTransport: transport,
    remoteNextionEnabled: remoteEnabled,
    remoteNextionConnected: connected,
    remoteNextionIp: connected ? ip : '',
    remoteNextionFirmwareVersion: connected ? '0.7.2' : '',
    remoteNextionProtocol: connected ? 'UDP v7' : '',
    nextionDisplayCompatibility: identityKnown ? 'NX8048P070_011' : '',
    nextionDisplayDetected: identityKnown,
    currentUpgradeVersionForComponent: key => ({version: key === 'remote-display' ? '0.7.2' : '6.0.0', build: ''}),
    latestUpgradeEntryForComponent: key => key === 'nextion' && withArtifact ? compatibleEntry
      : key === 'remote-display' ? {
          version: '0.7.3', buildDate: '', artifact: remoteFirmware,
          url: 'http://updates.example.test/binary/FlowIO_RemoteDisplay_ESP32-0.7.3.bin'
        } : null,
    splitUpgradeVersionStamp: version => ({version, build:'-'}),
    window: {location: {href: 'http://192.168.1.10/'}},
    remoteDisplayOtaUrl: ip => ip ? 'http://' + ip + '/' : '',
    nextionRecoveryEntries: () => [{compatibility:'NX8048P050_011', recovery:true}],
    compareFirmwareVersions: (a, b) => a.localeCompare(b),
    tr: (_, fallback) => fallback,
    URL, Object, String, Number, Map
  };
  vm.runInNewContext(rows + '\nthis.getRows=buildUpgradeComponentRows;', context);
  return context.getRows();
}
let list = buildContext(true,true,true);
assert.equal(list.length,2);
assert.equal(list[0].remoteNextion,true);
assert.equal(list[0].remoteNextionPortal,'http://192.168.1.25/');
assert.equal(list[0].actionDisabled,false);
assert.equal(list[0].recoveryRequired,false);
assert.equal(list[0].entry.artifact.display_compatibility,'NX8048P070_011');
assert.equal(list[1].current.version,'0.7.2','RemoteDisplay ESP32 firmware is not the Nextion version');
assert.equal(list[1].available.version,'0.7.3');
assert.equal(list[1].updateAvailable,true);
assert.match(list[1].statusMessage,/UDP v7/,'paired remote displays the verified UDP connection');
list=buildContext(true,false,true);
assert.equal(list.length,2,'Selected RemoteDisplay remains visible during a transient UDP outage');
assert.equal(list[0].key,'nextion','the main Nextion row stays available');
assert.equal(list[0].actionDisabled,true,'offline remote cannot flash local UART');
assert.equal(list[1].key,'remote-display');
assert.equal(list[1].actionDisabled,true,'offline RemoteDisplay firmware OTA must be disabled');
assert.equal(list[1].current.version,'-');
assert.match(list[1].statusMessage,/En attente de connexion/);
list=buildContext(true,true,true,true,'');
assert.equal(list.length,2,'Selected RemoteDisplay remains visible without an authenticated IP');
assert.equal(list[0].key,'nextion');
assert.equal(list[0].actionDisabled,true);
assert.equal(list[1].actionDisabled,true,'missing authenticated IP never permits OTA');
list=buildContext(true,true,false);
assert.equal(list[0].actionDisabled,false,'unidentified connected remote permits explicit model selection');
assert.equal(list[0].recoveryRequired,true,'same manual recovery UI as local Nextion');
assert.equal(list[0].recoveryEntries.length,1);
assert.equal(list[0].entry,null,'no automatic model choice in recovery');
assert.match(list[0].statusMessage,/sélectionnez son modèle/);
list=buildContext(true,false,false);
assert.equal(list[0].recoveryRequired,true);
assert.equal(list[0].actionDisabled,true,'disconnected remote cannot start recovery OTA');
list=buildContext(true,true,true,false);
assert.equal(list[0].actionDisabled,true,'missing matching TFT must fail closed');
list=buildContext(false,false,false);
assert.equal(list.length,1,'RemoteDisplay ESP32 OTA row is hidden in local mode');
assert.equal(list[0].remoteNextion,false);
assert.equal(list[0].recoveryRequired,true,'local recovery still permitted');
assert.equal(buildContext(false,false,false,true,'','none').length,0,'none exposes no Nextion OTA action');

assert.match(app,/row\.remoteNextion\)\s*\{/);
assert.match(app,/openRemoteDisplayOtaMonitor\(row\.remoteNextionPortal/);
assert.match(app,/mode: 'nextion', entry: selectedEntry/);
assert.match(app,/tft\.artifact\.display_compatibility !== nextionDisplayCompatibility/);
assert.match(app,/const recoveryRequired = def\.key === 'nextion' && hasManifest\s*&& !nextionIdentityKnown;/);
assert.match(app,/if \(isRecovery\) params\.set\('recovery_model', selectedModel\)/);
assert.match(app,/target\.searchParams\.set\('flowio_ota_embed', '1'\)/);
assert.match(app,/if \(mode === 'nextion'\) \{\s*\/\/ No iframe/);
assert.match(app,/remote-nextion\/start/);
assert.match(app,/startRemoteNextionFirmwareTransfer\(monitor\)/);
assert.match(app,/remote-nextion\/status/);
assert.match(app,/TFT.*SHA-256/);
assert.match(remote,/flowioOtaMode === "nextion"/);
assert.match(remote,/options\.extension === "\.tft"/);
assert.match(remote,/relayRemoteOta\("complete"\)/);
assert.match(remote,/endpoint: "\/api\/system\/nextion-firmware"/);
assert.match(udp,/DisplayIdentity = 6/);
assert.match(app,/function verifiedRemoteFirmwareEntry\(/);
assert.match(app,/\.filter\(\(def\) => def\.key !== 'remote-display' \|\| remoteNextionEnabled\)/);
assert.match(udp,/FirmwareInfo = 7/);
assert.match(app,/splitUpgradeVersionStamp\(remoteNextionFirmwareVersion \|\| '-'/);
assert.match(udp,/HmiUdpDisplayIdentityPayload/);
assert.match(firmware,/getActiveDisplayIdentity/);
assert.match(firmware,/remote Nextion OTA must use RemoteDisplay HTTP endpoint/);
assert.match(ui,/getActiveDisplayIdentity/);
assert.match(ui,/RemoteNextionDirectOnly/);
console.log('PASS: detected Nextion ordinary OTA and unidentified local/remote manual recovery selector');
console.log('PASS: offline RemoteDisplay stays visible but cannot flash the local UART or ESP32');
