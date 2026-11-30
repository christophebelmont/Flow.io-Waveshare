/* Auto-checking the Updates page: test real app.js functions, not a mock algorithm. */
'use strict';
const fs = require('node:fs');
const vm = require('node:vm');
const assert = require('node:assert/strict');
const path = require('node:path');
const ROOT = path.resolve(__dirname, '../..');
const app = fs.readFileSync(path.join(ROOT, 'data/webinterface/app.js'), 'utf8');

function portion(start, end) {
  const a = app.indexOf(start);
  const b = app.indexOf(end, a);
  assert.ok(a >= 0 && b > a, 'source contains ' + start + ' -> ' + end);
  return app.slice(a, b);
}

const checkWrapper = portion(
  '    async function checkFirmwareUpdates() {',
  '    async function runFirmwareUpdatesCheck() {'
);
const autoCheck = portion(
  '    function upgradeAutoCheckIsIdle(status) {',
  '    function calibrationNormalizeSensorKey(sensorKey) {'
);
const normal = () => ({ok:true,state:'idle',busy:false,pending:false});
let fwStatus = normal();
let config = {ok:true,update_host:'192.168.1.200:8000',update_path:'/binary'};
let session = null;
let remoteFirmware = {ok:true,stage:'idle'};
let remoteNextion = {ok:true,phase:'idle'};
let activePage = 'page-system';
let checks = 0;
let runHold = false;
let releaseRun = null;
let afterConfig = null;
const requests = [];

const context = vm.createContext({
  remoteOtaMonitor:null,
  document: {hidden:false},
  getActivePageId:()=>activePage,
  readUpgradeUiSession:()=>session,
  renderUpgradeJourney:()=>{},
  renderUpgradeCatalog:()=>{},
  resumeUpgradeReconnectFlow:()=>{},
  loadWebMeta:async()=>{},
  refreshUpgradeStatus:async()=>fwStatus,
  startUpgradeStatusPolling:()=>{},
  tr:(key,fallback)=>fallback,
  fetchOkJson:async(url)=>{
    requests.push(url);
    if(url==='/api/fwupdate/config') {
      if(afterConfig) await afterConfig();
      return config;
    }
    if(url==='/api/fwupdate/status') return fwStatus;
    if(url==='/api/upgrade/remote-legacy/status') return remoteFirmware;
    if(url==='/api/upgrade/remote-nextion/status') return remoteNextion;
    throw new Error('unexpected GET '+url);
  },
  runFirmwareUpdatesCheck:()=>{
    checks++;
    if(runHold) return new Promise(resolve=>{releaseRun=resolve});
    return Promise.resolve();
  },
  Promise, String, Number
});
vm.runInContext(
  'let upgradeCheckPromise=null;\nlet upgradePageVisitId=0;\n' +
  checkWrapper + '\n' + autoCheck +
  '\nthis.onShown=onUpgradePageShown; this.check=checkFirmwareUpdates;' +
  '\nthis.idle=upgradeAutoCheckIsIdle;',
  context
);

async function scenario(label, setup, expectedChecks, expectRequests) {
  checks=0;requests.length=0;runHold=false;releaseRun=null;afterConfig=null;
  fwStatus=normal();config={ok:true,update_host:'192.168.1.200:8000',update_path:'/binary'};
  session=null;remoteFirmware={ok:true,stage:'idle'};
  remoteNextion={ok:true,phase:'idle'};
  activePage='page-system';context.document.hidden=false;
  context.remoteOtaMonitor=null;
  if(setup) setup();
  await context.onShown();
  assert.equal(checks,expectedChecks,label);
  if(expectRequests) expectRequests(requests);
  console.log('PASS:',label);
}

(async()=>{
  await scenario('URL configured: automatically check when the Updates page opens',
    null,1,urls=>{
      assert.deepEqual(urls,[
        '/api/fwupdate/config',
        '/api/upgrade/remote-legacy/status',
        '/api/upgrade/remote-nextion/status',
        '/api/fwupdate/status'
      ]);
    });

  await scenario('URL omitted: no automatic manifest request',
    ()=>{config.update_host='';},0,urls=>{
      assert.deepEqual(urls,['/api/fwupdate/config']);
    });

  await scenario('Only an empty http:// scheme is not a configured server',
    ()=>{config.update_host='http://';},0);

  await scenario('Missing OTA config response does not trigger a check',
    ()=>{config={ok:false};},0);

  await scenario('OTA active on Flow.io: do not even read update config',
    ()=>{fwStatus={ok:true,state:'flashing',busy:true,pending:false};},
    0,urls=>assert.equal(urls.length,0));

  await scenario('Queued OTA: do not read update config',
    ()=>{fwStatus={ok:true,state:'queued',busy:true,pending:true};},
    0,urls=>assert.equal(urls.length,0));

  await scenario('No status: fail closed rather than starting an OTA check',
    ()=>{fwStatus=null;},0,urls=>assert.equal(urls.length,0));

  await scenario('Reconnect pending: do not compete with Flash',
    ()=>{session={phase:'reconnect',awaitingReconnect:true};},
    0,urls=>assert.equal(urls.length,0));

  await scenario('RemoteDisplay browser OTA active: skip',
    ()=>{context.remoteOtaMonitor={finished:false};},
    0,urls=>assert.equal(urls.length,0));

  await scenario('RemoteDisplay S3 relay active: skip',
    ()=>{remoteFirmware={ok:true,stage:'uploading',sent:4000,total:8000};},
    0);

  await scenario('Remote Nextion UART OTA active: skip',
    ()=>{remoteNextion={ok:true,phase:'verifying',sent:4000,total:8000};},
    0);

  await scenario('Remote Nextion status unavailable: fail closed',
    ()=>{remoteNextion=null;},0);

  await scenario('Terminal OTA (done, not busy) allows an automatic check',
    ()=>{fwStatus={ok:true,state:'done',busy:false,pending:false};
          session={phase:'done',awaitingReconnect:false};},
    1);

  await scenario('Page hidden: skip even with valid URL',
    ()=>{context.document.hidden=true;},0,urls=>assert.equal(urls.length,0));

  await scenario('Page changed during asynchronous config fetch: cancel auto check',
    ()=>{afterConfig=async()=>{activePage='page-dashboard'};},0,
    urls=>assert.deepEqual(urls,['/api/fwupdate/config']));

  // Lock shared by automatic page entry and the existing manual button:
  // back-to-back clicks cannot start two POST /api/fwupdate/check jobs.
  checks=0;runHold=true;
  const first=context.check(), second=context.check();
  assert.equal(checks,1);
  assert.equal(typeof releaseRun,'function');
  releaseRun();
  await Promise.all([first,second]);
  runHold=false;
  await context.check();
  assert.equal(checks,2,'a fresh manual request still works after completion');
  console.log('PASS: manual and automatic checks share one in-flight request');

  // A deliberately missing auto-check URL must NOT disable the manual button.
  config.update_host='';
  await context.check();
  assert.equal(checks,3);
  assert.match(app,/bindClickAction\(checkUpdatesBtn, \(\) => checkFirmwareUpdates\(\)\)/);
  assert.match(app,/['"]\/api\/fwupdate\/check['"]/);
  console.log('PASS: existing manual update check remains independent of auto-check URL gate');
})().catch(err=>{console.error(err);process.exitCode=1;});
