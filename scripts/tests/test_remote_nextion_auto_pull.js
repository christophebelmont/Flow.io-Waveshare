/* Flow.io -> UDP-paired RemoteDisplay TFT OTA; no browser cross-IP traffic. */
'use strict';
const fs = require('node:fs');
const vm = require('node:vm');
const assert = require('node:assert/strict');
const path = require('node:path');
const root = path.resolve(__dirname, '../..');
const app = fs.readFileSync(path.join(root, 'data/webinterface/app.js'), 'utf8');
const remote = fs.readFileSync(path.join(root, 'NextionRemoteDisplay/src/Modules/Network/WifiProvisioningModule/WifiProvisioningModule.cpp'), 'utf8');
const route = fs.readFileSync(path.join(root, 'src/Modules/Network/WebInterfaceModule/WebInterfaceServer.cpp'), 'utf8');
const worker = fs.readFileSync(path.join(root, 'src/Modules/Network/WebInterfaceModule/RemoteNextionOta.cpp'), 'utf8');
const name='FlowIO_Nextion_NX8048P070_011-7.0.0.tft';
const release={version:'7.0.0',url:'http://192.168.1.200/binary/'+name,
  artifact:{path:name,size:2272812,sha256:'a'.repeat(64),
    display_compatibility:'NX8048P070_011'}};
function monitor() {
  return {mode:'nextion', entry:release, downloadStarted:false, finished:false,
    close:{disabled:false},status:{textContent:''},meter:{value:0},
    percent:{textContent:'0%'}};
}
const start=app.indexOf('    async function startRemoteNextionFirmwareTransfer(monitor) {');
const end=app.indexOf('    // Do not wait indefinitely if an embedded firmware iframe is blocked.',start);
assert.ok(start>0 && end>start);
const code=app.slice(start,end);
let physicalModel='NX8048P070_011';
let responseQueue=[
  {phase:'connecting',sent:0,total:release.artifact.size},
  {phase:'verifying',sent:500000,total:release.artifact.size},
  {phase:'verified',sent:release.artifact.size,total:release.artifact.size},
  {phase:'uploading',sent:2048000,total:release.artifact.size},
  {phase:'done',sent:release.artifact.size,total:release.artifact.size}
];
const calls=[];
const first=monitor();
const context=vm.createContext({
  remoteOtaMonitor:first, remoteNextionIp:'192.168.1.180',
  nextionDisplayCompatibility:physicalModel,
  remoteDisplayReady:()=>true,
  latestUpgradeEntryForComponent:()=>release,
  nextionRecoveryEntries:()=>[],
  upgradeManifestState:{manifest:{},manifestUrl:'http://192.168.1.200/binary/manifest.json'},
  URLSearchParams,Number,String,Promise,
  setTimeout:(f)=>{f();return 1},
  fetch:async (url,options)=>{
    calls.push({url,options});
    if (url === '/api/upgrade/remote-nextion/start') {
      return {ok:true,status:202,json:async()=>({ok:true,state:'queued'})};
    }
    if (url === '/api/upgrade/remote-nextion/status') {
      return {ok:true,status:200,json:async()=>({ok:true,...responseQueue.shift()})};
    }
    throw new Error('Forbidden cross-IP request: '+url);
  }
});
vm.runInContext(code+'\nthis.start=startRemoteNextionFirmwareTransfer;',context);
(async()=>{
  await context.start(first);
  assert.equal(first.finished,true);
  assert.equal(first.meter.value,100);
  assert.match(first.status.textContent,/acquitté/);
  assert.equal(calls.length,6,'one command to S3, five lightweight S3 status reads');
  assert.equal(calls[0].url,'/api/upgrade/remote-nextion/start');
  assert.equal(calls[0].options.body.get('filename'),name);
  assert.equal(calls[0].options.body.get('size'),String(release.artifact.size));
  assert.equal(calls[0].options.body.get('sha256'),release.artifact.sha256);
  assert.equal(first.close.disabled,false);
  console.log('PASS: 7-inch Nextion TFT update from arbitrary Flow.io browser origin');

  const wrong=monitor();
  context.remoteOtaMonitor=wrong;
  context.nextionDisplayCompatibility='NX8048P050_011';
  calls.length=0;
  await context.start(wrong);
  assert.equal(calls.length,0,'wrong 5-inch/7-inch model must never send POST');
  assert.match(wrong.status.textContent,/modifié/);
  assert.equal(wrong.finished,true);
  console.log('PASS: no model mismatch, no flash of the wrong display');

  // DATA ERROR: no physical UART model can be read. An explicit selection
  // from the verified manifest must travel with the Flow.io -> RemoteDisplay
  // HTTP request. Never silently guess a model or use a stale NVS value.
  const recoveryEntry={...release, recovery:true, compatibility:'NX8048P070_011'};
  const recovery=monitor();
  recovery.entry=recoveryEntry;
  context.remoteOtaMonitor=recovery;
  context.nextionDisplayCompatibility='';
  context.nextionDisplayDetected=false;
  context.latestUpgradeEntryForComponent=()=>null;
  context.nextionRecoveryEntries=()=>[recoveryEntry];
  calls.length=0;
  responseQueue=[{phase:'done',sent:release.artifact.size,total:release.artifact.size}];
  await context.start(recovery);
  assert.equal(recovery.finished,true);
  assert.equal(recovery.meter.value,100);
  assert.equal(calls[0].url,'/api/upgrade/remote-nextion/start');
  assert.equal(calls[0].options.body.get('recovery_model'),'NX8048P070_011');
  assert.equal(calls[0].options.body.get('filename'),name);
  assert.equal(calls[0].options.body.get('sha256'),release.artifact.sha256);
  console.log('PASS: explicit 7-inch recovery from DATA ERROR forwards the selected model');

  const stale=recovery;
  // A different physical model detected while the dialog is open must
  // prevent an incompatible manual recovery from starting.
  const mismatch=monitor();
  mismatch.entry=recoveryEntry;
  context.remoteOtaMonitor=mismatch;
  context.nextionDisplayDetected=true;
  context.nextionDisplayCompatibility='NX8048P050_011';
  calls.length=0;
  await context.start(mismatch);
  assert.equal(calls.length,0);
  assert.match(mismatch.status.textContent,/modifié/);
  console.log('PASS: a new conflicting physical identity cancels manual recovery');

  context.nextionRecoveryEntries=()=>[];
  context.nextionDisplayDetected=false;
  context.nextionDisplayCompatibility='';
  const unlisted=monitor();
  unlisted.entry=recoveryEntry;
  context.remoteOtaMonitor=unlisted;
  calls.length=0;
  await context.start(unlisted);
  assert.equal(calls.length,0,'recovery must require a currently published manifest artifact');
  console.log('PASS: no recovery for an unlisted/expired manifest selection');

  context.latestUpgradeEntryForComponent=()=>release;
  context.nextionDisplayCompatibility='NX8048P070_011';
  const failure=monitor();
  context.remoteOtaMonitor=failure;
  calls.length=0;
  responseQueue=[{phase:'error',error:'tft_preverify_sha256_mismatch',sent:0,total:release.artifact.size}];
  await context.start(failure);
  assert.equal(failure.finished,true);
  assert.match(failure.status.textContent,/tft_preverify_sha256_mismatch/);
  assert.equal(failure.meter.value,0);
  console.log('PASS: SHA-256 failure never reports UART success');

  // Critical trust boundary: the RemoteDisplay endpoint accepts ONLY the
  // source IP authenticated via UDP, not an arbitrary LAN browser.
  assert.match(remote,/client\.remoteIP\(\)/);
  assert.match(remote,/getPairedFlowioIp/);
  assert.match(remote,/remote_tft_http_source_not_paired/);
  assert.ok(remote.indexOf('remote_tft_http_source_not_paired') <
    remote.indexOf('tft_preverify_sha256_mismatch'),
    'paired-IP check occurs before TFT download/Flash');
  assert.match(route,/server_\.on\("\/api\/upgrade\/remote-nextion\/start", HTTP_POST/);
  assert.match(worker,/http\.POST\(/);
  // Failure feedback includes the RemoteDisplay JSON error (rather than
  // losing the physical-UART denial behind a generic HTTP 503).
  assert.match(worker,/http\.getStreamPtr\(\)/);
  assert.match(worker,/responseBody\[160\]/);
  assert.match(worker,/deserializeJson\(failure, responseBody\)/);
  assert.match(worker,/remote_http_%d_%s/);
  assert.match(remote,/nextion_model_not_detected/);
  assert.match(worker,/remote_nextion_model_changed/);
  assert.match(worker,/request\["recovery_model"\] = job\.model/);
  assert.match(route,/recoveryRequested \? selectedModel : nullptr/);
  assert.match(remote,/NextionTftRecovery::allowed\(physicalKnown \? &physical : nullptr/);
  assert.match(remote,/tft_recovery_model_mismatch/);
  assert.match(worker,/remote_tft_result_unconfirmed/);
  assert.match(worker,/publish\("done", job\.size, job\.size\)/);
  assert.match(app,/if \(mode === 'nextion'\) \{\s*\/\/ No iframe/);
  assert.doesNotMatch(app,/startRemoteNextionFirmwarePull\(monitor\)/);
  console.log('PASS: S3 TCP source authentication and no browser-origin bypass');
})().catch(err=>{console.error(err);process.exitCode=1;});
