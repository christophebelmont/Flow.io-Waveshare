/* No-hardware regression of manifest-controlled Nextion OTA over RemoteDisplay. */
'use strict';
const fs = require('node:fs');
const vm = require('node:vm');
const assert = require('node:assert/strict');
const path = require('node:path');
const root = path.resolve(__dirname, '../..');
const app = fs.readFileSync(path.join(root, 'data/webinterface/app.js'), 'utf8');
const remote = fs.readFileSync(path.join(root, 'NextionRemoteDisplay/data/webinterface/light.js'), 'utf8');
const cpp = fs.readFileSync(path.join(root,
  'NextionRemoteDisplay/src/Modules/Network/WifiProvisioningModule/WifiProvisioningModule.cpp'), 'utf8');

function portion(text, first, last) {
  const a = text.indexOf(first);
  const b = text.indexOf(last, a);
  assert.ok(a >= 0 && b > a, 'source contains: ' + first + ' -> ' + last);
  return text.slice(a, b);
}

const name = 'FlowIO_Nextion_NX8048P070_011-7.0.0.tft';
const ip = '192.168.1.180';
const server = 'http://192.168.1.200';
const release = {
  url: server + '/binary/' + name,
  version: '7.0.0',
  artifact: {
    path: name, size: 838860,
    display_compatibility: 'NX8048P070_011',
    sha256: 'b'.repeat(64)
  }
};
const messages = [];
const monitor = {
  mode: 'nextion', entry: release, origin: 'http://' + ip,
  channel: 'a'.repeat(32), frame: {
    contentWindow: {postMessage: (value, origin) => messages.push({value,origin})}
  },
  downloadStarted: false,
  status: {textContent: ''},
  close: {disabled: false}
};
let model = 'NX8048P070_011';
const flowContext = vm.createContext({
  remoteOtaMonitor: monitor,
  remoteNextionIp: ip,
  remoteDisplayReady: () => true,
  remoteDisplayOtaUrl: (ip) => 'http://' + ip + '/',
  latestUpgradeEntryForComponent: () => release,
  upgradeManifestState: {manifest: {}, manifestUrl: server + '/binary/manifest.json'},
  nextionDisplayCompatibility: model,
  window: {location:{href:'http://192.168.1.112/'}},
  URL,Number,String
});
vm.runInContext(portion(app,
  '    function startRemoteNextionFirmwarePull(monitor) {',
  '    function handleRemoteNextionHandshakeTimeout(monitor) {') +
  '\nthis.startTft=startRemoteNextionFirmwarePull;', flowContext);
flowContext.startTft(monitor);
assert.equal(messages.length,1, 'exactly one manifest-selected command');
assert.equal(messages[0].origin,monitor.origin,'target origin must be exact');
assert.equal(messages[0].value.mode,'nextion');
assert.equal(messages[0].value.command,'pull-tft');
assert.equal(messages[0].value.filename,name);
assert.equal(messages[0].value.url,release.url);
assert.equal(messages[0].value.sha256,release.artifact.sha256);
assert.equal(messages[0].value.size,release.artifact.size);
assert.equal(messages[0].value.compatibility,model);
assert.equal(monitor.downloadStarted,true);
console.log('PASS: Flow.io selects the physical 7-inch Nextion TFT without a local file');

// The physical display model must match the manifest selection before ANY
// HTTP/Flash side effects.
model='NX8048P050_011';
const mismatched = {
  ...monitor, close:{disabled:false}, status:{textContent:''}, downloadStarted:false
};
flowContext.remoteOtaMonitor=mismatched;
flowContext.nextionDisplayCompatibility=model;
flowContext.startTft(mismatched);
assert.equal(messages.length,1,'model mismatch never sends a pull command');
assert.match(mismatched.status.textContent,/incompatible|modifié/);
console.log('PASS: different 5-inch/7-inch model is refused before UART');

const remoteCode = portion(remote,
  'async function pullManifestNextionFirmware(data) {',
  '// Only a paired Flow.io iframe may issue the manifest-selected OTA command.');
const nodes = {
  nextionFirmwareUpload: {disabled: false},
  nextionFirmwareProgress: {value: 0},
  nextionFirmwareStatus: {textContent: ''}
};
function readerFrom(lines) {
  let index = 0;
  const encoder = new TextEncoder();
  return { getReader: () => ({ read: async () => index < lines.length
    ? {done:false,value:encoder.encode(lines[index++])}
    : {done:true} })};
}
const reports = [];
const requests = [];
let response = {
  ok: true, body: readerFrom([
    '{"phase":"verify","sent":400000,"total":838860}\n',
    '{"phase":"verified","sent":838860,"total":838860}\n',
    '{"phase":"upload","sent":409600,"total":838860}\n',
    '{"phase":"upload","sent":835584,"total":838860}\n',
    '{"phase":"accepted","sent":838860,"total":838860}\n'
  ])
};
const remoteContext = vm.createContext({
  $: id => nodes[id],
  relayRemoteOta: (...args) => reports.push(args),
  fetch: async (url,options) => {requests.push({url,options});return response;},
  URL, Number, String, JSON, TextDecoder, Promise, Uint8Array
});
vm.runInContext(remoteCode +
  '\nthis.pullTft=pullManifestNextionFirmware;', remoteContext);
const command = messages[0].value;
(async()=>{
  await remoteContext.pullTft(command);
  assert.equal(requests.length,1,'TFT uses one same-origin metadata POST');
  assert.equal(requests[0].url,'/api/system/nextion-firmware/pull');
  assert.equal(requests[0].options.method,'POST');
  assert.deepEqual(JSON.parse(requests[0].options.body), {
    url: release.url, filename: name, size: release.artifact.size,
    sha256: release.artifact.sha256
  });
  assert.equal(nodes.nextionFirmwareProgress.value,100);
  assert.equal(nodes.nextionFirmwareUpload.disabled,false);
  assert.deepEqual(reports.map(x=>x[0]),
    ['verify','verified','upload','upload','accepted','complete']);
  assert.match(nodes.nextionFirmwareStatus.textContent,/acquitté/);
  console.log('PASS: streamed SHA-256 preverification and UART ACK progress, no polling');

  // Refused model before HTTP: no network request and no accidental UART write.
  requests.length=0;reports.length=0;
  await remoteContext.pullTft({...command,compatibility:'NX8048P050_011'});
  assert.equal(requests.length,0);
  assert.equal(reports[0][0],'error');

  // The RemoteDisplay must never report success after an HTTP 409 model error.
  response={ok:false,status:409,json:async()=>({error:'tft_model_mismatch'})};
  requests.length=0;reports.length=0;
  await remoteContext.pullTft(command);
  assert.equal(requests.length,1);
  assert.equal(reports.some(x=>x[0]==='accepted'),false);
  assert.equal(reports[0][0],'error');
  assert.match(String(reports[0][3]),/tft_model_mismatch/);

  // The handler verifies SHA-256 and model BEFORE issuing whmi-wri.
  const preverify = cpp.indexOf('strcmp(digestText, expectedSha)');
  const uart = cpp.indexOf('hmiSvc_->uploadNextionFirmware(', preverify);
  assert.ok(preverify>=0 && uart>preverify, 'preverify precedes the UART command');
  assert.match(cpp,/report\("accepted", imageSize\)/);
  assert.doesNotMatch(app,/Télécharger le TFT compatible :/);
  console.log('PASS: incorrect model / corrupt file rejection and no manual Flow.io file chooser');
})().catch(err=>{console.error(err);process.exitCode=1;});
