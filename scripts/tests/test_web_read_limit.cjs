const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const source = fs.readFileSync('data/webinterface/app.js', 'utf8');
const turn = () => new Promise(resolve => setImmediate(resolve));
const releases = [];
const started = [];
const cache = {};
let automatic = false, active = 0, maximum = 0;
const context = vm.createContext({
  poolLogicDeviceIoOutputNames: cache,
  poolLogicDeviceIoOutputModule: slot => 'output' + slot,
  AbortController, setTimeout, clearTimeout,
  flowCfgPoolDeviceOptionsPromise:null, flowCfgPoolDeviceOptions:null,
  flowCfgPoolDeviceOptionsTs:0, flowCfgPoolDeviceOptionsTtlMs:20000,
  cfgTreeNameGeneration:0, cfgTreeNodeTextNames:{}, updateCfgTreeVisibleNodeLabel:()=>{},
  fetchWithBusyRetry: async (url, options) => {
    started.push(url);
    if (url === 'network-error') throw new Error('offline');
    active++;
    maximum = Math.max(maximum, active);
    return { ok: true, json: async () => {
      if (automatic || options?.method === 'POST') await turn();
      else await new Promise(resolve => releases.push(resolve));
      active--;
      if (url === 'invalid-json') throw new Error('invalid JSON');
      if (url === '/api/runtime/pooldevice_options?config=1')
        return {ok:true,outputs:[],options:Array.from({length:24},(_,value)=>({value,outputName:' Output '+value+' '}))};
      return {ok:true};
    } };
  }
});
const { loadFunctions } = require('./app_function_test_support.cjs');
loadFunctions(source, context, ['createRequestLimiter']);
loadFunctions(source, context, ['fetchJsonResponse','fetchOkJson','ensureOkJsonResponse','fetchConfigJson','ensureFlowCfgPoolDeviceOptions','loadPoolLogicDeviceSlotLabels']);
(async () => {
  const reads = [0, 1, 2].map(i => context.fetchJsonResponse('read' + i));
  await turn();
  assert.equal(started.length, 2); // Headers alone do not free admission.
  await context.fetchJsonResponse('write', { method: 'POST' });
  assert.equal(started.length, 3); // Writes do not wait behind background reads.
  releases.shift()();
  await turn();
  assert.equal(started.at(-1), 'read2');
  releases.splice(0).forEach(release => release());
  await Promise.all(reads);
  await turn();
  automatic = true;
  const outcomes = await Promise.allSettled([
    context.fetchJsonResponse('network-error'),
    context.fetchJsonResponse('invalid-json'),
    context.fetchJsonResponse('after-error')
  ]);
  assert.equal(outcomes[0].status, 'rejected');
  assert.equal(outcomes[1].value.data, null);
  assert.equal(outcomes[2].status, 'fulfilled');
  await turn();
  maximum = 0;
  const before = started.length;
  await Promise.all([
    ...Array.from({length:24},()=>context.loadPoolLogicDeviceSlotLabels(false)),
    context.fetchJsonResponse('documentation')
  ]);
  assert.equal(maximum, 2); // All 24 labels share admission with other JSON reads.
  assert.equal(started.length - before, 2);
  for (let slot = 0; slot < 24; slot++) assert.equal(cache[slot], 'Output ' + slot);
  const cached = started.length;
  await context.loadPoolLogicDeviceSlotLabels(false);
  assert.equal(started.length, cached);
  await context.loadPoolLogicDeviceSlotLabels(true);
  assert.equal(started.length, cached + 1);
  console.log('JSON reads: shared limit=2 through body reception, writes bypass, error recovery, 24 labels, cache and forced reload OK');
})().catch(error => { console.error(error); process.exitCode = 1; });
