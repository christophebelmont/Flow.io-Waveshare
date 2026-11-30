/* RemoteDisplay OTA browser simulations: no network or Flash. */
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
    mode:'firmware', entry: {version:'0.7.3',url:'http://192.168.1.200/binary/FlowIO_RemoteDisplay_ESP32-0.7.3.bin'},
    frame: {contentWindow:{}}, origin:'http://192.168.1.180',
    channel:'a'.repeat(32), handshakeTimer:17,
    handshakeFailed:false, bridgeSupported:false, pullSupported:false,
    downloadStarted:false, finished:false,
    meter:{value:0}, percent:{textContent:'0%'},
    status:{textContent:''}, close:{disabled:false}
  };
}
const eventFor = (m, phase, extra) => ({
  source:m.frame.contentWindow,origin:m.origin,
  data:{protocol:'flowio-remote-ota-v1',channel:m.channel,
    mode:'firmware',phase,...extra}
});

const handlers = portion(app,
  '    function handleRemoteOtaHandshakeTimeout(monitor) {',
  '    function openRemoteDisplayOtaMonitor(remoteUrl, options) {');
let starts = [], legacy = [];
const context = vm.createContext({
  remoteOtaMonitor:null,remoteNextionIp:'192.168.1.180',
  remoteDisplayReady:()=>true,
  remoteDisplayOtaUrl:(ip)=>'http://' + ip + '/',
  tr:(_k,fallback)=>fallback,
  startRemoteFirmwareUpload:(m)=>starts.push(m),
  startLegacyRemoteFirmwareTransfer:(m)=>legacy.push(m),
  clearTimeout:()=>{},
  URL,Number,String
});
vm.runInContext(handlers +
  '\nthis.onStatus=onRemoteOtaProgressMessage;' +
  '\nthis.onTimeout=handleRemoteOtaHandshakeTimeout;', context);

const modern=monitor();
context.remoteOtaMonitor=modern;
context.onStatus(eventFor(modern,'ready',{auto_pull_v1:true,auto_upload_v1:true}));
assert.equal(modern.pullSupported,true);
assert.equal(starts.pop(),modern);

const outsider=monitor();
context.remoteOtaMonitor=outsider;
context.onStatus({...eventFor(outsider,'ready',{auto_pull_v1:true}),
  origin:'http://192.168.1.103'});
context.onStatus({...eventFor(outsider,'ready',{auto_pull_v1:true}),
  data:{...eventFor(outsider,'ready').data,channel:'b'.repeat(32)}});
context.onStatus({...eventFor(outsider,'ready',{auto_pull_v1:true}),source:{}});
assert.equal(outsider.downloadStarted,false,'cross-origin and cross-channel rejected');

const original072=monitor();
context.remoteOtaMonitor=original072;
context.onTimeout(original072);
assert.equal(original072.handshakeFailed,true,'legacy iframe cannot handshake');
assert.equal(legacy.pop(),original072,'automatic relay offered without local file');
assert.equal(original072.finished,false,'firmware not flashed just by timeout');
assert.equal(starts.length,0,'must not send a native pull command to 0.7.2');

const sending=monitor();
sending.downloadStarted=true;
context.remoteOtaMonitor=sending;
context.onStatus(eventFor(sending,'upload',{sent:32768,total:65536}));
assert.equal(sending.meter.value,50);
assert.equal(sending.percent.textContent,'50%');
assert.equal(sending.close.disabled,true);
context.onStatus(eventFor(sending,'accepted',{}));
context.onStatus(eventFor(sending,'complete',{}));
assert.equal(sending.finished,true);

// The existing hashing utility must still work for ordinary HTTP origins.
const shaCode = portion(app,
  '    function remoteOtaSha256Hex(buffer) {',
  '    async function remoteOtaFirmwareDigest(buffer) {');
const shaContext=vm.createContext({});
vm.runInContext(shaCode+'\nthis.hash=remoteOtaSha256Hex;',shaContext);
assert.equal(shaContext.hash(new Uint8Array([0x61,0x62,0x63]).buffer),
  'ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad');

// The original 0.7.2 version string contains stray nested C++ quotes:
// ""0.7.2"+20261130.140315. Test that actual legacy metadata can pass
// the OTA safety gate; the previous simulation only used "-".
const versionFunctions = portion(app,
  '    function splitUpgradeVersionStamp(rawVersion, fallbackBuildDate) {',
  '    function upgradeBuildStampValue(rawValue) {');
const versionContext = vm.createContext({ Date, Number, String,
  currentWebLocaleTag:()=> 'fr-FR' });
vm.runInContext(versionFunctions +
  '\nthis.splitUpgradeVersionStamp=splitUpgradeVersionStamp;', versionContext);
const installedLegacyVersion = versionContext.splitUpgradeVersionStamp(
  '""0.7.2"+20261130.140315', '').version;
assert.equal(installedLegacyVersion,'0.7.2',
  'the literal 0.7.2 version from the real device must normalize correctly');
assert.equal(versionContext.splitUpgradeVersionStamp(
  '"0.7.2"+20261130.140315', '').version,'0.7.2');
assert.equal(versionContext.splitUpgradeVersionStamp(
  '0.7.3+20261201.010203', '').version,'0.7.3');
assert.equal(versionContext.splitUpgradeVersionStamp('', '').version,'-');

// Simulate the automatic Flow.io-side 0.7.2 migration. Browser must NOT
// read remote binary bytes, request CORS, or POST firmware to another origin.
const automatic = portion(app,
  '    async function startLegacyRemoteFirmwareTransfer(monitor) {',
  '    function startRemoteFirmwareUpload(monitor) {');
const relay=monitor();
const calls=[];
const states=[
  {ok:true,stage:'downloading',sent:512,total:4096},
  {ok:true,stage:'verifying',sent:4096,total:4096},
  {ok:true,stage:'uploading',sent:2048,total:4096},
  {ok:true,stage:'confirming',sent:4096,total:4096},
  {ok:true,stage:'done',sent:4096,total:4096}
];
const release={url:relay.entry.url,artifact:{
  path:'FlowIO_RemoteDisplay_ESP32-0.7.3.bin',size:4096,sha256:'a'.repeat(64)
}};
const relayContext=vm.createContext({
  remoteOtaMonitor:relay,
  remoteNextionIp:'192.168.1.180',
  remoteDisplayReady:()=>true,
  remoteDisplayOtaUrl:(ip)=>'http://' + ip + '/',
  verifiedRemoteFirmwareEntry:()=>release,
  upgradeManifestState:{manifest:{},manifestUrl:release.url},
  currentUpgradeVersionForComponent:()=>({version:installedLegacyVersion}),
  tr:(_k,fallback)=>fallback,
  URL,URLSearchParams,Number,String,Promise,
  setTimeout:(callback)=>{callback();return 1;},
  fetch:async(url, options)=>{
    calls.push({url,options});
    if (url === '/api/upgrade/remote-legacy/start') return {
      ok:true,status:202,json:async()=>({ok:true,state:'queued'})
    };
    if (url === '/api/upgrade/remote-legacy/status') return {
      ok:true,status:200,json:async()=>states.shift()
    };
    throw new Error('unexpected network URL ' + url);
  }
});
vm.runInContext(automatic+'\nthis.startLegacy=startLegacyRemoteFirmwareTransfer;',relayContext);
(async()=>{
  await relayContext.startLegacy(relay);
  assert.equal(calls[0].url,'/api/upgrade/remote-legacy/start');
  assert.equal(calls[0].options.method,'POST');
  assert.equal(calls[0].options.body.get('filename'),release.artifact.path);
  assert.equal(calls[0].options.body.get('sha256'),release.artifact.sha256);
  assert.equal(calls[0].options.body.get('size'),String(release.artifact.size));
  assert.equal(calls.length,6,'one start, five same-origin state reads');
  assert.equal(relay.meter.value,100,'100% only after confirmed firmware');
  assert.equal(relay.finished,true);
  assert.match(relay.status.textContent,/confirmé par UDP/);
  console.log('PASS: original 0.7.2 automated through Flow.io without release server changes');
})().catch(err=>{console.error(err);process.exitCode=1;});

assert.match(app,/if \(!monitor\.pullSupported\)\s*\{[\s\S]*?void startLegacyRemoteFirmwareTransfer\(monitor\)/);
assert.match(app,/command: 'pull-url'/);
assert.doesNotMatch(app,/fetch\(release\.url/);
assert.doesNotMatch(app,/command: 'upload-file'/);
assert.doesNotMatch(app,/function installLegacyRemoteFirmware/);
assert.match(remote,/data\.command !== "pull-url"/);
assert.match(remote,/auto_pull_v1: flowioOtaMode === "1"/);
assert.match(remote,/trustedFlowioParent\(\)/);
assert.match(remoteHttp,/Update\.write\(portalFileBuf_, \(size_t\)bytesRead\)/);
assert.match(remoteHttp,/handleFirmwarePull_\(/);
console.log('PASS: native 0.7.3 pull unchanged; trust boundary and progress checks');
