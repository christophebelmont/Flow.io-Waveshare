// Minimal DOM simulation for the production dashboard's incremental rendering.
'use strict';
const assert = require('node:assert/strict');
const source = require('node:fs').readFileSync(process.argv[2], 'utf8');
const extract = (start, end) => {
  const i = source.indexOf(start), j = source.indexOf(end, i + start.length);
  assert.ok(i >= 0 && j > i, 'missing production block: ' + start);
  return source.slice(i, j);
};
let created = 0;
class FakeNode {
  constructor(tagName) {
    this.tagName = String(tagName).toUpperCase();
    this.children = [];
    this.parentNode = null;
    this.dataset = {};
    this.className = '';
    this._text = '';
    this.listeners = 0;
    this.attributes = {};
    const properties = new Map();
    this.style = {
      setProperty: (key, value) => properties.set(key, value),
      getPropertyValue: key => properties.get(key) || ''
    };
    this.classList = {
      contains: key => this.className.split(/\s+/).includes(key),
      add: key => { if (!this.classList.contains(key)) this.className = (this.className + ' ' + key).trim(); },
      toggle: (key, enabled) => {
        const parts = this.className.split(/\s+/).filter(item => item && item !== key);
        if (enabled) parts.push(key);
        this.className = parts.join(' ');
      }
    };
  }
  set textContent(value) { this._text = String(value); this.children = []; }
  get textContent() { return this._text + this.children.map(node => node.textContent).join(''); }
  appendChild(node) { this.children.push(node); node.parentNode = this; return node; }
  replaceChild(node, previous) {
    const index = this.children.indexOf(previous);
    assert.ok(index >= 0);
    this.children[index] = node;
    node.parentNode = this;
    previous.parentNode = null;
  }
  setAttribute(name, value) { this.attributes[name] = String(value); }
  getAttribute(name) { return this.attributes[name] || null; }
  addEventListener() { this.listeners++; }
  get lastElementChild() { return this.children[this.children.length - 1]; }
  remove() {
    if (!this.parentNode) return;
    this.parentNode.children.splice(this.parentNode.children.indexOf(this), 1);
    this.parentNode = null;
  }
  querySelector(selector) {
    const queue = [...this.children];
    while (queue.length) {
      const node = queue.shift();
      if (selector.startsWith('.') ? node.classList.contains(selector.slice(1)) :
          node.tagName.toLowerCase() === selector.toLowerCase()) return node;
      queue.push(...node.children);
    }
    return null;
  }
}
const document = {
  createElement: tag => { created++; return new FakeNode(tag); },
  getElementById: () => ({focus() {}})
};

function testGauges() {
  const funcs = extract('    function buildDashboardGauge(slot, accent) {',
                        '    function resolveDashboardGauge(') +
                extract('    function updateDashboardGaugeNode(wrap, slot) {',
                        '    function refreshPoolMeasuresView(');
  const gauges = new FakeNode('div');
  const inputs = [
    {key:'pool.water_temp',label:'Eau',value:'25.0',unit:'°C',available:true,rangeMin:0,rangeMax:50},
    {key:'pool.air_temp',label:'Air',value:'22.0',unit:'°C',available:true,rangeMin:0,rangeMax:50},
    {key:'pool.ph',label:'pH',value:'7.2',unit:'',available:true,rangeMin:6,rangeMax:8},
    {key:'pool.orp',label:'ORP',value:'650',unit:'mV',available:true,rangeMin:0,rangeMax:1000}
  ];
  const state = {sondes:{slots:inputs}};
  const defs = inputs.map((input,index) => ({key:input.key,accent:['blue','cyan','green','orange'][index]}));
  const split = slot => slot.available
    ? {value:String(slot.value),unit:slot.unit}
    : {value:'--',unit:''};
  const render = new Function(
    'document','dashGauges','poolMeasureDomainState','dashboardGaugeDefs','splitPoolSondeValue','resolveDashboardGauge',
    funcs + '\nreturn renderDashboardGauges;'
  )(document, gauges, state, defs, split, (def, st) => st.slots.find(slot => slot.key === def.key));
  render();
  assert.equal(gauges.children.length, 4);
  const original = [...gauges.children], count = created;
  render();
  assert.equal(created, count, 'unchanged gauges must create zero nodes');
  original.forEach((gauge,index) => assert.equal(gauge,gauges.children[index]));
  inputs[0] = {...inputs[0],value:'30.0',label:'Water'};
  render();
  assert.equal(created,count,'updating sensor value must reuse ring');
  assert.equal(original[0].querySelector('.dash-gauge-val').textContent,'30.0');
  assert.equal(original[0].querySelector('.dash-gauge-name').textContent,'Water');
  assert.equal(original[0].querySelector('.dash-gauge').style.getPropertyValue('--dash-gauge-deg'),'162deg');
  inputs[0] = {...inputs[0],available:false};
  render();
  assert.equal(original[0].querySelector('.dash-gauge-val').textContent,'--');
  assert.equal(original[0].querySelector('.dash-gauge-unit'),null);
  assert.ok(original[0].classList.contains('is-unavailable'));
}

function testDomainScope() {
  const body = extract('    function renderPoolMeasuresGrid(changedDomain) {',
                       '    // The header and ConfigStore select share');
  const counts = {equipements:0,sondes:0,alarm:0,gauges:0,mode:0};
  const render = new Function(
    'normalizeRuntimeMeasureDomainKey','dashboardDomainContainers','reconcileDashboardMeasureCards',
    'buildDashboardDomainFragment','renderDashboardGauges','renderDashboardModeControl',
    body + '\nreturn renderPoolMeasuresGrid;'
  )(
    key => ['mode','equipements','sondes','alarm'].includes(key) ? key : '',
    () => ({equipements:{key:'equipements'},sondes:{key:'sondes'},alarm:{key:'alarm'}}),
    container => counts[container.key]++, key => key, () => counts.gauges++, () => counts.mode++
  );
  render('sondes');
  render('mode');
  render('equipements');
  assert.deepEqual(counts,{equipements:1,sondes:1,alarm:0,gauges:1,mode:1});
  render();
  assert.deepEqual(counts,{equipements:2,sondes:2,alarm:1,gauges:2,mode:2});
}

function testTabs() {
  const body = extract('    function renderMeasureDomainTabs() {',
                       '    function selectMobileMeasureDomain(domainKey)');
  const panel = new FakeNode('div');
  const states = {mode:{loading:false},equipements:{loading:true},sondes:{loading:false},alarm:{loading:false}};
  const tabUi = new Function(
    'document','poolMeasuresDomains','poolMeasureDomainState','runtimeMeasureDomainKeys',
    'formatRuntimeDomainTabLabel','formatRuntimeDomainLabel','selectMobileMeasureDomain',
    'let selectedMobileMeasureDomain = "mode";\n'+body+'\nreturn {render:renderMeasureDomainTabs,select:v=>selectedMobileMeasureDomain=v};'
  )(document,panel,states,['mode','equipements','sondes','alarm'],key=>key,key=>key.toUpperCase(),()=>{});
  tabUi.render();
  const original = [...panel.children];
  const previousListeners = original.map(node=>node.listeners);
  states.equipements.loading = false;
  tabUi.select('sondes');
  const count = created;
  tabUi.render();
  assert.equal(count, created, 'tabs must not be rebuilt during refresh');
  original.forEach((node,index)=>{
    assert.equal(node,panel.children[index]);
    assert.equal(node.listeners,previousListeners[index]);
  });
  assert.equal(panel.children[2].getAttribute('aria-selected'),'true');
  assert.equal(panel.children[1].classList.contains('is-loading'),false);
}

async function testModuleReads() {
  const body = extract('    async function loadPoolConfig(forceRefresh) {',
                       '    function stopPoolAiPreviewPolling()');
  const docs = [
    ...Array.from({length:8},(_,index)=>({module:'poollogic/module'+index})),
    ...Array.from({length:3},(_,index)=>({module:'poollogic/disinfection'+index}))
  ];
  let active=0, maxActive=0, reads=0, rendered=null;
  const loader = new Function(
    'poolConfigEnsureDocs','poolConfigModuleDefs','poolDisinfectionModeDefs',
    'poolConfigFetchModule','fetchPoolAlarmSlots','poolConfigRender',
    'poolConfigRenderSkeleton','poolConfigRenderError','invalidatePoolDashboardSlots',
    'let poolConfigReqSeq=0, poolConfigLoadedOnce=false, poolConfigModulesCache=null;\n' +
    body + '\nreturn {loadPoolConfig,getState:()=>({poolConfigLoadedOnce,poolConfigModulesCache})};'
  )(
    async()=>{},docs.slice(0,8),docs.slice(8),
    async module => {
      active++;maxActive=Math.max(maxActive,active);reads++;
      await Promise.resolve();await Promise.resolve();
      active--;
      return {module,data:{name:module}};
    },
    async()=>[],(modules,alarms)=>{rendered={modules,alarms}},()=>{},
    ()=>{throw new Error('unexpected load failure')},()=>{}
  );
  await loader.loadPoolConfig(false);
  assert.equal(reads,11);
  assert.equal(maxActive,2);
  assert.equal(Object.keys(rendered.modules).length,11);
  assert.equal(loader.getState().poolConfigLoadedOnce,true);
}

(async()=>{
  testGauges();
  testDomainScope();
  testTabs();
  await testModuleReads();
  process.stdout.write('dashboard incremental DOM tests OK\n');
})().catch(err=>{console.error(err);process.exitCode=1;});
