/* Browser-free functional tests for cross-IP OTA telemetry (no network). */
'use strict';
const fs = require('node:fs');
const vm = require('node:vm');
const assert = require('node:assert/strict');
const path = require('node:path');

const root = path.resolve(__dirname, '../..');
const app = fs.readFileSync(path.join(root, 'data/webinterface/app.js'), 'utf8');
const remote = fs.readFileSync(path.join(root, 'NextionRemoteDisplay/data/webinterface/light.js'), 'utf8');

function portion(text, first, last) {
  const start = text.indexOf(first);
  if (start < 0) throw new Error('Missing start: ' + first);
  const end = text.indexOf(last, start);
  if (end < 0) throw new Error('Missing end: ' + last);
  return text.slice(start, end);
}
const ipv4Code = portion(app, '    function remoteDisplayOtaUrl(ip) {',
  '    function buildUpgradeComponentRows() {');
const ipCtx = vm.createContext({ URL });
vm.runInContext(ipv4Code + '\nthis.makeUrl=remoteDisplayOtaUrl;', ipCtx);
assert.equal(ipCtx.makeUrl('192.168.1.25'), 'http://192.168.1.25/');
for (const ip of ['127.0.0.1', '0.0.0.0', '256.0.0.2',
                  '192.168.1.007', 'https://192.168.1.5', 'not-an-ip']) {
  assert.equal(ipCtx.makeUrl(ip), '', 'Rejected non-peer IP: ' + ip);
}

const iframeWindow = {};
const monitor = {
  frame: { contentWindow: iframeWindow },
  origin: 'http://192.168.1.25',
  channel: 'a'.repeat(32),
  meter: { value: 0 },
  percent: { textContent: '' },
  status: { textContent: '' },
  close: { disabled: false }
};
const hostCtx = vm.createContext({
  remoteOtaMonitor: monitor,
  tr: (key, fallback) => fallback,
  Number, String
});
const handler = portion(app, '    function onRemoteOtaProgressMessage(event) {',
  '    function openRemoteDisplayOtaMonitor(remoteUrl, options) {');
vm.runInContext(handler + '\nthis.onStatus=onRemoteOtaProgressMessage;', hostCtx);
const event = {
  source: iframeWindow,
  origin: monitor.origin,
  data: {
    protocol: 'flowio-remote-ota-v1',
    channel: monitor.channel,
    phase: 'upload',
    sent: 17,
    total: 100
  }
};
hostCtx.onStatus(event);
assert.equal(monitor.meter.value, 17);
assert.equal(monitor.percent.textContent, '17%');
assert.equal(monitor.close.disabled, true);
hostCtx.onStatus({...event, origin: 'http://192.168.1.26',
                  data: {...event.data, sent: 80}});
assert.equal(monitor.meter.value, 17, 'reject wrong IP origin');
hostCtx.onStatus({...event, data: {...event.data, channel: 'x'.repeat(32), sent: 80}});
assert.equal(monitor.meter.value, 17, 'reject wrong channel');
hostCtx.onStatus({...event, source: {}});
assert.equal(monitor.meter.value, 17, 'reject wrong iframe window');
hostCtx.onStatus({...event, data: {...event.data, sent: 100, total: 1000}});
assert.equal(monitor.meter.value, 17, 'progress must remain monotonic');
hostCtx.onStatus({...event, data: {...event.data, phase: 'accepted'}});
assert.equal(monitor.meter.value, 100, 'HTTP 202 confirms all bytes received');
assert.equal(monitor.close.disabled, true);
hostCtx.onStatus({...event, data: {...event.data, phase: 'complete'}});
assert.equal(monitor.close.disabled, false);

const bridge = portion(remote, 'const $ = (id) => document.getElementById(id);',
  'const ui = {');
const sent = [];
const remoteWindow = {
  location: {
    search: '?flowio_ota_embed=1',
    hash: '#parent_origin=http%3A%2F%2F192.168.1.10&channel=' + monitor.channel
  },
  parent: { postMessage: (data, origin) => sent.push({ data, origin }) }
};
const bridgeCtx = vm.createContext({
  window: remoteWindow,
  document: { body: { classList: { add: (name) => {
    assert.equal(name, 'flowio-ota-embed');
  } } } },
  URL, URLSearchParams, Uint8Array, Number, String, Promise,
  setTimeout, clearTimeout
});
vm.runInContext(bridge + '\nthis.sendOta=relayRemoteOta;', bridgeCtx);
bridgeCtx.sendOta('upload', 41, 90);
assert.equal(sent.length, 1);
assert.equal(sent[0].origin, 'http://192.168.1.10');
assert.equal(sent[0].data.protocol, 'flowio-remote-ota-v1');
assert.equal(sent[0].data.auto_upload_v1, true, 'new remote firmware announces automatic upload capability');
assert.equal(sent[0].data.sent, 41);
assert.equal(sent[0].data.total, 90);

// SHA-256 must work even when Flow.io is loaded over local HTTP, where the
// browser deliberately does not expose crypto.subtle.
const shaSource = portion(app, '    function remoteOtaSha256Hex(buffer) {',
  '    async function remoteOtaFirmwareDigest(buffer) {');
const shaContext = vm.createContext({});
vm.runInContext(shaSource + '\nthis.hash=remoteOtaSha256Hex;', shaContext);
assert.equal(shaContext.hash(new Uint8Array([0x61,0x62,0x63]).buffer),
  'ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad');
assert.equal(shaContext.hash(new Uint8Array().buffer),
  'e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855');
vm.runInContext("pairedFlowioIp = '192.168.1.10'; this.trusted = trustedFlowioParent;", bridgeCtx);
assert.equal(bridgeCtx.trusted(), true, 'paired Flow.io origin accepted');
vm.runInContext("pairedFlowioIp = '192.168.1.11';", bridgeCtx);
assert.equal(bridgeCtx.trusted(), false, 'unpaired web parent cannot flash remote ESP32');
assert.match(app,/frame\.style\.position = 'absolute'/);
assert.match(app,/frame\.setAttribute\('loading', 'eager'\)/);
assert.match(app,/if \(mode === 'nextion'\) panel\.appendChild\(fallback\)/);
assert.match(app,/remoteDisplayReady\(\)/);
assert.match(remote,/data\.command !== "upload-file"/);
assert.match(remote,/event\.origin !== flowioRelayOrigin/);

// A remote running older firmware may never send the new browser "ready"
 // capability message. Test the fallback path without waiting 3 minutes.
const handshakeCode = portion(app,
  '    function handleRemoteOtaHandshakeTimeout(monitor) {',
  '    function openRemoteDisplayOtaMonitor(remoteUrl, options) {');
let starts = [];
let timerClears = [];
let peerOnline = true;
const handshakeMonitor = () => ({
  mode: 'firmware', entry: {version:'0.7.2'},
  frame: {contentWindow: iframeWindow}, origin: 'http://192.168.1.25',
  channel: 'a'.repeat(32), handshakeTimer: 123,
  handshakeFailed: false, bridgeSupported: false, downloadStarted: false,
  meter: {value:0}, percent:{textContent:'0%'},
  status:{textContent:'firmware selected'}, close:{disabled:false}
});
const handshakeCtx = vm.createContext({
  remoteOtaMonitor: null, remoteNextionIp: '192.168.1.25',
  remoteDisplayReady: () => peerOnline,
  remoteDisplayOtaUrl: ip => 'http://' + ip + '/',
  tr: (key, fallback) => fallback,
  startRemoteFirmwareUpload: candidate => starts.push(candidate),
  clearTimeout: token => timerClears.push(token),
  URL, Number, String, setTimeout, Promise
});
vm.runInContext(handshakeCode +
  '\nthis.onStatus=onRemoteOtaProgressMessage;' +
  '\nthis.onTimeout=handleRemoteOtaHandshakeTimeout;', handshakeCtx);

// No handshake: start a verified legacy migration path, never remain at 0%.
const legacy = handshakeMonitor();
handshakeCtx.remoteOtaMonitor = legacy;
handshakeCtx.onTimeout(legacy);
assert.equal(starts.length,1);
assert.equal(starts[0], legacy);
assert.equal(legacy.downloadStarted,true);
assert.equal(legacy.bridgeSupported,false);
assert.match(legacy.status.textContent,/Pas de réponse du canal OTA/);
assert.equal(legacy.close.disabled,true);
// A late "ready" must not restart the upload or overwrite its status.
handshakeCtx.onStatus({...event,data:{
  ...event.data, phase:'ready', auto_upload_v1:true
}});
assert.equal(starts.length,1);
assert.match(legacy.status.textContent,/Pas de réponse du canal OTA/);

// New firmware handshake: existing postMessage transfer, no legacy fallback.
starts = [];
const modern = handshakeMonitor();
handshakeCtx.remoteOtaMonitor = modern;
handshakeCtx.onStatus({...event,data:{
  ...event.data, phase:'ready', auto_upload_v1:true
}});
assert.equal(modern.bridgeSupported,true);
assert.equal(modern.downloadStarted,true);
assert.equal(starts.length,1);
assert.ok(timerClears.includes(123));
handshakeCtx.onTimeout(modern);
assert.equal(starts.length,1,'no fallback after bridge ready');

// Old firmware that sends ready but lacks auto_upload_v1 uses compatibility.
starts = [];
const oldReady = handshakeMonitor();
handshakeCtx.remoteOtaMonitor = oldReady;
handshakeCtx.onStatus({...event,data:{
  ...event.data, phase:'ready'
}});
assert.equal(oldReady.bridgeSupported,false);
assert.equal(starts.length,1);

// An explicit authentication rejection MUST NOT be bypassed by legacy POST.
starts = [];
const rejected = handshakeMonitor();
handshakeCtx.remoteOtaMonitor = rejected;
handshakeCtx.onStatus({...event,data:{
  ...event.data, phase:'error'
}});
handshakeCtx.onTimeout(rejected);
assert.equal(starts.length,0);
assert.equal(rejected.handshakeFailed,true);
assert.equal(rejected.close.disabled,false);

// If the authenticated UDP peer disappears, cancel before download/flash.
const lostPeer = handshakeMonitor();
handshakeCtx.remoteOtaMonitor = lostPeer;
peerOnline = false;
handshakeCtx.onTimeout(lostPeer);
assert.equal(starts.length,0);
assert.equal(lostPeer.close.disabled,false);
assert.match(lostPeer.status.textContent,/déconnecté/);

console.log('PASS: ready timeout starts legacy migration; new bridge, late ready, rejected peer, offline cases');
console.log('PASS: real-byte progress, peer-IP validation, origin/channel/source checks');
console.log('PASS: embedded remote-to-parent telemetry without an HTTP request');
