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
    mode:'firmware', entry: {version:'2026.12.1',url:'http://192.168.1.200/binary/FlowIO_RemoteDisplay_ESP32-2026.12.1.bin'},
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
    mode:m.mode,phase,...extra}
});

const handlers = portion(app,
  '    function handleRemoteOtaHandshakeTimeout(monitor) {',
  '    function openRemoteDisplayOtaMonitor(remoteUrl, options) {');
let starts = [], legacy = [], tftStarts = [];
const context = vm.createContext({
  remoteOtaMonitor:null,remoteNextionIp:'192.168.1.180',
  remoteDisplayReady:()=>true,
  remoteDisplayOtaUrl:(ip)=>'http://' + ip + '/',
  tr:(_k,fallback)=>fallback,
  startRemoteFirmwareUpload:(m)=>starts.push(m),
  startLegacyRemoteFirmwareTransfer:(m)=>legacy.push(m),
  startRemoteNextionFirmwarePull:(m)=>tftStarts.push(m),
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

const modernTft=monitor();
modernTft.mode='nextion';
context.remoteOtaMonitor=modernTft;
context.onStatus(eventFor(modernTft,'ready',{auto_nextion_pull_v1:true}));
assert.equal(tftStarts.length,0,
  'Nextion OTA must not depend on a cross-origin browser iframe');
assert.equal(starts.length,0,'never use ESP32 firmware uploader for a TFT');
context.onStatus(eventFor(modernTft,'verify',{sent:500,total:1000}));
assert.equal(modernTft.meter.value,15,'first 30% reserved for SHA-256 verification');
context.onStatus(eventFor(modernTft,'verified',{}));
assert.equal(modernTft.meter.value,30);
context.onStatus(eventFor(modernTft,'upload',{sent:500,total:1000}));
assert.equal(modernTft.meter.value,62,'UART ACK progress follows verified download');
context.onStatus(eventFor(modernTft,'accepted',{}));
context.onStatus(eventFor(modernTft,'complete',{}));
assert.equal(modernTft.finished,true);
assert.equal(modernTft.meter.value,100);

const obsoleteTft=monitor();
obsoleteTft.mode='nextion';
context.remoteOtaMonitor=obsoleteTft;
context.onStatus(eventFor(obsoleteTft,'ready',{auto_nextion_pull_v1:false}));
assert.equal(obsoleteTft.finished,false,
  'old remote iframe messages must be ignored; Nextion OTA is S3 initiated');
assert.equal(obsoleteTft.downloadStarted,false);
assert.equal(tftStarts.length,0,'no local file or cross-origin iframe TFT action');

const outsider=monitor();
context.remoteOtaMonitor=outsider;
context.onStatus({...eventFor(outsider,'ready',{auto_pull_v1:true}),
  origin:'http://192.168.1.103'});
context.onStatus({...eventFor(outsider,'ready',{auto_pull_v1:true}),
  data:{...eventFor(outsider,'ready').data,channel:'b'.repeat(32)}});
context.onStatus({...eventFor(outsider,'ready',{auto_pull_v1:true}),source:{}});
context.onStatus({...eventFor(outsider,'error',{error:'flowio_parent_origin_not_paired'}),
  origin:'http://192.168.1.103'});
assert.equal(outsider.downloadStarted,false,'cross-origin and cross-channel rejected');
assert.equal(legacy.length,0,'untrusted error events cannot start a relay');

const deniedModernBridge=monitor();
context.remoteOtaMonitor=deniedModernBridge;
context.onStatus(eventFor(deniedModernBridge,'error',
  {error:'flowio_parent_origin_not_paired'}));
assert.equal(deniedModernBridge.handshakeFailed,true,
  'a paired iframe refusal is handled before native pull');
assert.equal(deniedModernBridge.fallbackReason,'flowio_parent_origin_not_paired');
assert.equal(legacy.pop(),deniedModernBridge,
  '0.7.3 can recover through Flow.io to the latest firmware if no Flash transfer started');
context.onStatus(eventFor(deniedModernBridge,'ready',
  {auto_pull_v1:true,auto_upload_v1:true}));
assert.equal(starts.length,0,'late ready cannot launch concurrent OTA');

const nativeFailed=monitor();
nativeFailed.downloadStarted=true;
context.remoteOtaMonitor=nativeFailed;
context.onStatus(eventFor(nativeFailed,'error',{error:'firmware_flash_write_failed'}));
assert.equal(legacy.length,0,'never start a second Flash upload after native pull began');
assert.equal(nativeFailed.finished,true,'native failure is surfaced, not retried');
assert.match(nativeFailed.status.textContent,/firmware_flash_write_failed/);

const original072=monitor();
context.remoteOtaMonitor=original072;
context.onTimeout(original072);
assert.equal(original072.handshakeFailed,true,'legacy iframe cannot handshake');
assert.equal(legacy.pop(),original072,'automatic relay offered without local file');
assert.equal(original072.finished,false,'firmware not flashed just by timeout');
assert.equal(starts.length,0,'must not send a native pull command to 0.7.2');

// A dual-slot 0.7.1 has the legacy HTTP POST but no iframe/pull bridge.
const dualSlot071=monitor();
context.remoteOtaMonitor=dualSlot071;
context.onTimeout(dualSlot071);
assert.equal(dualSlot071.handshakeFailed,true);
assert.equal(legacy.pop(),dualSlot071,'0.7.1 should use Flow.io relay instead of native pull');
assert.equal(starts.length,0,'do not invoke unsupported native pull on 0.7.1');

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
assert.equal(versionContext.splitUpgradeVersionStamp(
  '"0.7.1"+20261105.120000', '').version,'0.7.1');
assert.equal(versionContext.splitUpgradeVersionStamp(
  '2026.12.1+20261201.010203', '').version,'2026.12.1');
assert.equal(versionContext.splitUpgradeVersionStamp(
  '1.0.1+20261201.010203', '').version,'1.0.1');
assert.equal(versionContext.splitUpgradeVersionStamp('', '').version,'-');

// Simulate the automatic Flow.io-side 0.7.1/0.7.2 migration. Browser must NOT
// read remote binary bytes, request CORS, or POST firmware to another origin.
const automatic = portion(app,
  '    async function startLegacyRemoteFirmwareTransfer(monitor) {',
  '    function startRemoteFirmwareUpload(monitor) {');
const relay=monitor();
const calls=[];
const states=[
  {ok:true,stage:'downloading',sent:512,total:4096},
  {ok:true,stage:'verifying',sent:4096,total:4096},
  {ok:true,stage:'waiting_peer',sent:4096,total:4096},
  {ok:true,stage:'uploading',sent:2048,total:4096},
  {ok:true,stage:'confirming',sent:4096,total:4096},
  {ok:true,stage:'done',sent:4096,total:4096}
];
const release={url:relay.entry.url,version:'2026.12.1',artifact:{
  path:'FlowIO_RemoteDisplay_ESP32-2026.12.1.bin',size:4096,sha256:'a'.repeat(64)
}};
let installedFirmwareVersion=installedLegacyVersion;
const relayContext=vm.createContext({
  remoteOtaMonitor:relay,
  remoteNextionIp:'192.168.1.180',
  remoteDisplayReady:()=>true,
  remoteDisplayOtaUrl:(ip)=>'http://' + ip + '/',
  verifiedRemoteFirmwareEntry:()=>release,
  upgradeManifestState:{manifest:{},manifestUrl:release.url},
  currentUpgradeVersionForComponent:()=>({version:installedFirmwareVersion}),
  compareFirmwareVersions:(a,b)=>{
    const x=String(a).split('.').map(Number), y=String(b).split('.').map(Number);
    for(let i=0;i<3;i++){if(x[i]!==y[i]) return x[i]>y[i]?1:-1}
    return 0;
  },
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
  assert.equal(calls.length,7,'one start, six same-origin state reads including peer reauthentication');
  assert.equal(relay.meter.value,100,'100% only after confirmed firmware');
  assert.equal(relay.finished,true);
  assert.match(relay.status.textContent,/confirmé par UDP/);
  assert.equal(legacy.length,0,'only selected bridge timeouts/errors start S3 relay');
  console.log('PASS: original 0.7.2 automated through Flow.io without release server changes');

  // 0.7.1 built after the Nov 5 dual-slot migration exposes the old raw-POST
  // endpoint, so it must reach 2026.12.1 without an intermediate release.
  installedFirmwareVersion='0.7.1';
  const from071=monitor();
  relayContext.remoteOtaMonitor=from071;
  calls.length=0;
  states.push({ok:true,stage:'uploading',sent:4096,total:4096},
    {ok:true,stage:'done',sent:4096,total:4096});
  await relayContext.startLegacy(from071);
  assert.equal(calls[0].url,'/api/upgrade/remote-legacy/start');
  assert.equal(calls[0].options.body.get('filename'),
    'FlowIO_RemoteDisplay_ESP32-2026.12.1.bin');
  assert.equal(from071.finished,true);
  assert.equal(from071.meter.value,100);
  assert.match(from071.status.textContent,/confirmé par UDP/);
  console.log('PASS: dual-slot 0.7.1 -> 2026.12.1 via Flow.io relay');

  // Do not widen the legacy gate to undocumented builds before 0.7.1.
  installedFirmwareVersion='0.7.0';
  const unsupported=monitor();
  relayContext.remoteOtaMonitor=unsupported;
  calls.length=0;
  await relayContext.startLegacy(unsupported);
  assert.equal(calls.length,0,'0.7.0 must still be rejected');
  assert.match(unsupported.status.textContent,/Relais OTA refusé/);

  // Native 0.7.3 can be refused by the embedded iframe BEFORE the pull starts
  // (e.g. Flow.io accessed by a hostname rather than its UDP-paired IP).
  // The 0.7.3 -> 2026.12.1 version upgrade remains compatible with the S3 relay.
  installedFirmwareVersion='0.7.3';
  const nativePeerRecovery=monitor();
  nativePeerRecovery.fallbackReason='flowio_parent_origin_not_paired';
  relayContext.remoteOtaMonitor=nativePeerRecovery;
  calls.length=0;
  states.push({ok:true,stage:'uploading',sent:4096,total:4096},
    {ok:true,stage:'done',sent:4096,total:4096});
  await relayContext.startLegacy(nativePeerRecovery);
  assert.equal(calls[0].url,'/api/upgrade/remote-legacy/start',
    '0.7.3 -> 2026.12.1 uses the safe S3 relay');
  assert.equal(nativePeerRecovery.finished,true);
  assert.equal(nativePeerRecovery.meter.value,100);
  assert.match(nativePeerRecovery.status.textContent,/confirmé par UDP/);
  console.log('PASS: 0.7.3 -> 2026.12.1 recovery before native Flash begins');

  // Once upgraded, a fresh build of 2026.12.1 must also be accepted.
  installedFirmwareVersion='2026.12.1';
  const sameVersionPeer=monitor();
  relayContext.remoteOtaMonitor=sameVersionPeer;
  calls.length=0;
  states.push({ok:true,stage:'uploading',sent:4096,total:4096},
    {ok:true,stage:'done',sent:4096,total:4096});
  await relayContext.startLegacy(sameVersionPeer);
  assert.equal(calls[0].url,'/api/upgrade/remote-legacy/start',
    '2026.12.1 new-build updates can use the fallback without a downgrade');
  assert.equal(sameVersionPeer.finished,true);
  console.log('PASS: 2026.12.1 -> 2026.12.1 build-only update');


  // A higher installed semantic version must never be downgraded by fallback.
  installedFirmwareVersion='2026.12.2';
  const newerPeer=monitor();
  relayContext.remoteOtaMonitor=newerPeer;
  calls.length=0;
  await relayContext.startLegacy(newerPeer);
  assert.equal(calls.length,0,'no S3 request for a downgrade');
  assert.match(newerPeer.status.textContent,/Relais OTA refusé/);
  console.log('PASS: no automatic downgrade, no duplicate Flash after native error');
})().catch(err=>{console.error(err);process.exitCode=1;});

assert.match(app,/if \(!monitor\.pullSupported\)\s*\{[\s\S]*?void startLegacyRemoteFirmwareTransfer\(monitor\)/);
assert.match(app,/compareFirmwareVersions\(current, '0\.7\.1'\) < 0/);
assert.match(app,/command: 'pull-url'/);
assert.match(app,/phase === 'waiting_peer'/);
assert.match(app,/udp_peer_reconnect_timeout/);
assert.doesNotMatch(app,/fetch\(release\.url/);
assert.doesNotMatch(app,/command: 'upload-file'/);
assert.doesNotMatch(app,/function installLegacyRemoteFirmware/);
assert.match(remote,/data\.command === "pull-url"/);
assert.match(remote,/data\.command === "pull-tft"/);
assert.match(remote,/auto_pull_v1: flowioOtaMode === "1"/);
assert.match(remote,/trustedFlowioParent\(\)/);
assert.match(remote,/relayRemoteOta\("error", 0, 0, reason\)/);
assert.match(app,/flowio_parent_origin_not_paired|canal_http_refuse_avant_transfert/);
assert.match(remoteHttp,/Update\.write\(portalFileBuf_, \(size_t\)bytesRead\)/);
assert.match(remoteHttp,/handleFirmwarePull_\(/);
console.log('PASS: native 0.7.3+ pull remains compatible with 2026.12.1; trust boundary and progress checks');
