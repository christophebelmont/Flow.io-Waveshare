const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const { chromium } = require('playwright');
const { loadFunctions } = require('./app_function_test_support.cjs');
const source = fs.readFileSync('data/webinterface/app.js','utf8');
const context = vm.createContext({});
loadFunctions(source, context, [
  'poolLogicDeviceSlotRef','loadPoolSections','arrangeOutputFields','configGroup','portConnected',
  'arrangeInputFields','renderConfigFields','arrangeRobotDays','storeConfigFieldInitialValue',
  'readConfigFieldValue','configFieldIsDirty','normalizeDigitalInputConfigKey','isDigitalInputConfigModule',
  'parseDigitalInputModeValue','isCounterModeOnlyConfigField','buildPatchJsonFromFields','buildFlowCfgSingleFieldPatchJson'
]);
(async () => {
  const browser = await chromium.launch({executablePath:process.env.FLOWIO_TEST_BROWSER || undefined});
  try {
    const page = await browser.newPage();
    await page.addScriptTag({content:Object.values(context).map(String).join('\n')});
    const result = await page.evaluate(async () => {
      const area = document.createElement('div');
      document.body.append(area);
      const db = {'poollogic/devices':{dis_pump_slot:2,heater_slot:2},
        'poollogic/chlorine':{dis_setpoint:700,dis_kp:3},'poollogic/heater':{temp:28}};
      const noop = () => {};
      Object.assign(window, {
        flowCfgApplyBtn:{}, flowCfgCurrentModule:'io/output/d02', flowCfgApplyPerFieldEnabled:()=>false,
        configDocFor:(_,key)=>({label:key}), configEnumOptionsForField:()=>null,
        configNumericConstraint:()=>null,configNumericKind:(_,v)=>typeof v==='string'?'string':'int',
        configFieldNormalizedInitialValue:(_,v)=>v,formatConfigValueForDisplay:String,
        updateControlFieldApplyState:noop,updatePrimaryCfgApplyState:noop,closeAnchoredPopover:noop,
        validateConfigFieldValue:()=>true,parseConfigNumericValue:Number,nettoyerNomFlowCfg:String,
        readConfigFieldValueStrict:readConfigFieldValue,appliquerFlowCfgField:noop,
        buildCounterValueField:()=>null,ensureCfgDocsForModule:noop,tr:(_,s)=>s,
        fetchWithBusyRetry:async url=>({ok:true,json:async()=>({ok:true,data:db[decodeURIComponent(url.split('=')[1])]})})
      });
      const field = key => area.querySelector('[data-key="'+key+'"]');
      const set = (key,v) => {const node=field(key);node.value=v;node.dispatchEvent(new Event('change'));};
      const titles = () => Array.from(area.querySelectorAll('legend'),x=>x.textContent);
      const check = (v,msg) => {if(!v) throw Error(msg);};
      for (let n=0;n<32;n++) {
        const id='a'+String(n).padStart(2,'0'), path='io/input/'+id;
        renderConfigFields(area,path,{[id+'_name']:'probe',[id+'_prec']:2,[id+'_unit']:'V',
          binding_port:0,secondary_binding_port:8,[id+'_c0']:6,[id+'_c1']:4,secondary_c0:7,secondary_c1:2});
        arrangeInputFields(area,path);
        check(titles().length===3 && field(id+'_c0').disabled && !field('secondary_c1').disabled,id);
        set('binding_port',4);set('secondary_binding_port',65535);
        check(!field(id+'_c1').disabled && field('secondary_c0').disabled && field(id+'_c0').value==='6',id);
      }
      renderConfigFields(area,'poollogic/refill',{fill_max_min:60,fill_min_on_s:30});
      check(area.querySelector('[data-key]').dataset.key==='fill_min_on_s','minimum first');
      set('fill_max_min',0);
      check(JSON.parse(buildPatchJsonFromFields(area,'poollogic/refill'))['poollogic/refill'].fill_max_min===0,'no timeout');
      const path='io/input/i00';
      renderConfigFields(area,path,{i00_name:'Flow',mode:0,flow_unit:1,counter_reset:0,edge_mode:1,
        counter_debounce_us:40,i00_c0:2,i00_prec:1,i00_active_high:1,i00_pull_mode:0,binding_port:4,secondary_binding_port:0});
      arrangeInputFields(area,path);
      check(titles().length===3 && field('edge_mode').disabled,'state');
      set('mode',1);check(!field('counter_reset').disabled && field('flow_unit').disabled,'count');
      set('mode',2);check(field('counter_reset').disabled && !field('flow_unit').disabled,'flow');
      renderConfigFields(area,flowCfgCurrentModule,{d02_name:'out',d02_initial_on:0,binding_port:4,driver:'{}',flow_l_h:10});
      arrangeOutputFields(area,2,await loadPoolSections(2));
      check(titles().join('/')==='Variables/Comportement au démarrage/Commande équipement/Configuration des sorties physiques/PoolLogic/Paramètres spécifiques','order');
      set('dis_setpoint',750);
      const patch=JSON.parse(buildPatchJsonFromFields(area,flowCfgCurrentModule));
      check(!patch['poollogic/heater'] && !('dis_kp' in patch['poollogic/chlorine']),'untouched');
      check(JSON.parse(buildFlowCfgSingleFieldPatchJson(flowCfgCurrentModule,field('dis_setpoint')))['poollogic/chlorine'].dis_setpoint===750,'single');
      Object.assign(db['poollogic/chlorine'],patch['poollogic/chlorine']);
      renderConfigFields(area,'poollogic/chlorine',db['poollogic/chlorine']);
      check(field('dis_setpoint').value==='750','D02 to chlorine');
      set('dis_setpoint',775);
      Object.assign(db['poollogic/chlorine'],JSON.parse(buildPatchJsonFromFields(area,'poollogic/chlorine'))['poollogic/chlorine']);
      db['poollogic/devices']={dis_pump_slot:7,heater_slot:255};
      check(!(await loadPoolSections(2)).length,'unassigned');
      return (await loadPoolSections(7))[0].data.dis_setpoint;
    });
    assert.equal(result,775);
    console.log('PASS: analog calibration, digital modes, shared PoolLogic patch and reassignment');
  } finally {await browser.close();}
})().catch(err=>{console.error(err);process.exitCode=1;});
