/* RemoteDisplay OTA regression simulations (browser-free, no network/Flash). */
'use strict';
const fs = require('node:fs');
const vm = require('node:vm');
const assert = require('node:assert/strict');
const path = require('node:path');
const root = path.resolve(__dirname, '../..');
const app = fs.readFileSync(path.join(root, 'data/webinterface/app.js'), 'utf8');
const remote = fs.readFileSync(path.join(root, 'NextionRemoteDisplay/data/webinterface/light.js'), 'utf8');
const remoteHttp = fs.readFileSync(path.join(root,
  'NextionRemoteDisplay/src/Modules/Network/WifiProvisioningModule/WifiProvisioningModule.cpp'), 'utf8');

function portion(text, first, last) {
  const start = text.indexOf(first);
  if (start < 0) throw new Error('Missing start: ' + first);
  const end = text.indexOf(last, start);
  if (end < 0) throw new Error('Missing end: ' + last);
  return text.slice(start, end);
}
function monitor() {
  return {
    mode: 'firmware', entry: {version:'0.7.3'},
    frame: {contentWindow: {}}, origin: 'http://192.168.1.180',
    channel: 'a'.repeat(32), handshakeTimer: 17,
    handshakeFailed:false, bridgeSupported:false, pullSupported:false,
    downloadStarted:false, finished:false,
    meter: {value:0}, percent:{textContent:'0%'},
    status:{textContent:''}, close:{disabled:false}
  };
}
const eventFor = (m, phase, extra) => ({
  source:m.frame.contentWindow, origin:m.origin,
  data:{protocol:'flowio-remote-ota-v1', channel:m.channel,
        mode:'firmware', phase, ...extra}
});

// Test the optional bridge capability and original 0.7.2's missing handshake.
const handlers = portion(app,
  '    function handleRemoteOtaHandshakeTimeout(monitor) {',
  '    function openRemoteDisplayOtaMonitor(remoteUrl, options) {');
let starts = [];
let legacy = [];
const context = vm.createContext({
  remoteOtaMonitor:null, remoteNextionIp:'192.168.1.180',
  remoteDisplayReady:()=>true,
  remoteDisplayOtaUrl:(ip)=>'http://' + ip + '/',
  tr:(_k,fallback)=>fallback,
  startRemoteFirmwareUpload:(m)=>starts.push(m),
  showLegacyRemoteMigration:(m)=>legacy.push(m),
  clearTimeout:()=>{},
  URL, Number, String
});
vm.runInContext(handlers +
  '\nthis.onStatus=onRemoteOtaProgressMessage;' +
  '\nthis.onTimeout=handleRemoteOtaHandshakeTimeout;', context);

const old = monitor();
context.remoteOtaMonitor = old;
context.onStatus(eventFor(old, 'ready', {auto_pull_v1:false, auto_upload_v1:true}));
assert.equal(old.pullSupported, false, 'a bridge without pull cannot use automatic HTTP');
assert.equal(old.bridgeSupported, true, 'a bridge-enabled peer may still lack HTTP pull');
assert.equal(old.downloadStarted, true);
assert.equal(starts.pop(), old);

const modern = monitor();
context.remoteOtaMonitor = modern;
context.onStatus(eventFor(modern, 'ready', {auto_pull_v1:true, auto_upload_v1:true}));
assert.equal(modern.pullSupported, true, '0.7.3 native pull');
assert.equal(starts.pop(), modern);

const outsider = monitor();
context.remoteOtaMonitor = outsider;
context.onStatus({...eventFor(outsider, 'ready', {auto_upload_v1:true}),
                  origin:'http://192.168.1.103'});
assert.equal(outsider.downloadStarted, false, 'wrong origin denied');
context.onStatus({...eventFor(outsider, 'ready', {auto_upload_v1:true}),
                  data:{...eventFor(outsider, 'ready').data, channel:'b'.repeat(32)}});
assert.equal(outsider.downloadStarted, false, 'wrong channel denied');
context.onStatus({...eventFor(outsider, 'ready', {auto_upload_v1:true}),
                  source:{}});
assert.equal(outsider.downloadStarted, false, 'wrong iframe denied');

const stalled = monitor();
context.remoteOtaMonitor = stalled;
context.onTimeout(stalled);
assert.equal(stalled.finished, false, 'missing iframe handshake offers the safe local migration');
assert.equal(stalled.handshakeFailed, true);
assert.equal(legacy.pop(), stalled, '0.7.2 must not need a postMessage bridge');
assert.equal(starts.length, 0, 'timeout must never start flashing automatically');

const sending = monitor();
sending.downloadStarted = true;
context.remoteOtaMonitor = sending;
context.onStatus(eventFor(sending, 'upload', {sent: 32768, total:65536}));
assert.equal(sending.meter.value, 50, 'real byte progress');
assert.equal(sending.percent.textContent, '50%');
assert.equal(sending.close.disabled, true);
context.onStatus(eventFor(sending, 'accepted', {}));
assert.equal(sending.meter.value, 100);
context.onStatus(eventFor(sending, 'complete', {}));
assert.equal(sending.finished, true);
assert.equal(sending.close.disabled, false);

// Validate SHA-256 compatibility without crypto.subtle (ordinary HTTP page).
const shaCode = portion(app,
  '    function remoteOtaSha256Hex(buffer) {',
  '    async function remoteOtaFirmwareDigest(buffer) {');
const shaContext = vm.createContext({});
vm.runInContext(shaCode + '\nthis.hash=remoteOtaSha256Hex;', shaContext);
const abc = new Uint8Array([0x61,0x62,0x63]);
assert.equal(shaContext.hash(abc.buffer),
  'ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad');
assert.equal(shaContext.hash(new Uint8Array().buffer),
  'e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855');

// The 0.7.2 upgrade must not attempt a CORS-restricted browser GET.
assert.match(app,/function showLegacyRemoteMigration\(monitor\)/);
assert.match(app,/function installLegacyRemoteFirmware\(monitor, fileInput, install\)/);
assert.match(app,/if \(!monitor\.pullSupported\)\s*\{\s*showLegacyRemoteMigration\(monitor\)/);
assert.match(app,/const bytes = await file\.arrayBuffer\(\)/);
assert.match(app,/actual !== String\(release\.artifact\.sha256\)\.toLowerCase\(\)/);
assert.match(app,/file\.size !== Number\(release\.artifact\.size\)/);
assert.match(app,/file\.name !== release\.artifact\.path/);
assert.match(app,/mode: 'no-cors'/);
assert.match(app,/body: new Blob\(\[bytes\]\)/);
assert.match(app,/monitor.origin \+ '\/api\/system\/firmware'/);
assert.match(app,/confirmLegacyRemoteMigration\(monitor\)/);
assert.doesNotMatch(app,/command: 'upload-file'/);
assert.match(app,/command: 'pull-url'/);
assert.doesNotMatch(app,/fetch\(release\.url/);
assert.match(remote,/data\.command !== "pull-url"/);
assert.match(remote,/auto_pull_v1: flowioOtaMode === "1"/);
assert.match(remote,/trustedFlowioParent\(\)/);
assert.match(remoteHttp,/Update\.write\(portalFileBuf_, \(size_t\)bytesRead\)/);
assert.match(remoteHttp,/handleFirmwarePull_\(/);
assert.match(remoteHttp,/mbedtls_sha256_finish/);

// Simulate actual original-0.7.2 migration through the safe no-CORS POST.
const legacyCode = portion(app,
  '    async function confirmLegacyRemoteMigration(monitor) {',
  '    function startRemoteFirmwareUpload(monitor) {');
const legacyMonitor = monitor();
legacyMonitor.migration = {style:{display:'grid'}};
legacyMonitor.entry.url = 'http://192.168.1.200/binary/FlowIO_RemoteDisplay_ESP32-0.7.3.bin';
const fileName = 'FlowIO_RemoteDisplay_ESP32-0.7.3.bin';
const imageBytes = new Uint8Array(4096);
const fileInput = {files:[{name:fileName, size:imageBytes.length,
  arrayBuffer:async()=>imageBytes.buffer}]};
const button = {disabled:false};
const legacyPosts = [];
const release = {url:legacyMonitor.entry.url,artifact:{
  path:fileName,size:imageBytes.length,sha256:'a'.repeat(64)}};
const legacyContext = vm.createContext({
  remoteOtaMonitor:legacyMonitor, remoteNextionIp:'192.168.1.180',
  remoteDisplayReady:()=>true,
  remoteDisplayOtaUrl:(ip)=>'http://' + ip + '/',
  verifiedRemoteFirmwareEntry:()=>release,
  upgradeManifestState:{manifest:{},manifestUrl:release.url},
  remoteOtaFirmwareDigest:async()=> 'a'.repeat(64),
  splitUpgradeVersionStamp:(v)=>({version:v.split('+')[0]}),
  tr:(_k,fallback)=>fallback,
  fetch:async(url, options)=>{
    if (url === 'http://192.168.1.180/api/system/firmware') {
      legacyPosts.push(options);
      return {type:'opaque',status:0};
    }
    assert.equal(url,'/api/web/meta', 'verify only against Flow.io after transfer');
    return {ok:true,json:async()=>({
      remote_nextion_connected:true,
      remote_nextion_ip:'192.168.1.180',
      remote_nextion_firmware_version:'0.7.3+20261130.180000'
    })};
  },
  setTimeout:(fn)=>{fn();return 1;},
  Blob,URL,Number,String
});
vm.runInContext(legacyCode+'\nthis.legacyInstall=installLegacyRemoteFirmware;',legacyContext);
(async()=>{
  await legacyContext.legacyInstall(legacyMonitor,fileInput,button);
  assert.equal(legacyPosts.length,1, 'exactly one firmware POST to the legacy 0.7.2 endpoint');
  assert.equal(legacyPosts[0].method,'POST');
  assert.equal(legacyPosts[0].mode,'no-cors');
  assert.equal(legacyPosts[0].credentials,'omit');
  assert.equal(legacyPosts[0].body.size,imageBytes.length);
  assert.equal(legacyPosts[0].body.type,'', 'no non-safelisted content type');
  assert.equal(legacyMonitor.finished,true, 'only a new UDP firmware announcement succeeds');
  assert.match(legacyMonitor.status.textContent,/confirmé par UDP/);
  console.log('PASS: raw 0.7.2 POST, no CORS, manifest verification and UDP confirmation');
})().catch(err=>{console.error(err);process.exitCode=1;});

console.log('PASS: optional bridge vs 0.7.3 pull, iframe origin/channel, 0.7.2 timeout');
console.log('PASS: browser SHA-256 without CORS, manifest file guards and two OTA commands');
console.log('PASS: real-byte progress, Flash receiver contracts');
