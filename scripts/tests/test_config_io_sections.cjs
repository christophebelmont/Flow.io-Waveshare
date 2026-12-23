const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const { chromium } = require('playwright');
const { loadFunctions } = require('./app_function_test_support.cjs');
const source = fs.readFileSync('data/webinterface/app.js','utf8');
const context = vm.createContext({});
loadFunctions(source, context, [
  'poolLogicDeviceSlotRef','buildFlowSwitch','setRuntimeActionAttribute','setRuntimeActionDisabled','readPoolModule','isPoolSensorReference','poolSensorOptionKeys','loadPoolSensorSections','loadPoolSections','insertPoolSections','arrangeOutputFields','configGroup','portConnected',
  'arrangeInputFields','renderConfigFields','arrangeRobotDays','storeConfigFieldInitialValue',
  'readConfigFieldValue','configFieldIsDirty','normalizeDigitalInputConfigKey','isDigitalInputConfigModule',
  'parseDigitalInputModeValue','isCounterModeOnlyConfigField','configConditionMatches','buildPatchJsonFromFields','buildFlowCfgSingleFieldPatchJson'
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
        configDocFor:(_,key)=>key.startsWith('mqtt_')
          ? {label:key,visible_when:{fields:['binding_port','secondary_binding_port'],equals:400}} : {label:key}, configEnumOptionsForField:()=>null,
        configNumericConstraint:()=>null,configNumericKind:(_,v)=>typeof v==='string'?'string':'int',
        configFieldNormalizedInitialValue:(_,v)=>v,formatConfigValueForDisplay:String,
        updateControlFieldApplyState:noop,updatePrimaryCfgApplyState:noop,closeAnchoredPopover:noop,
        validateConfigFieldValue:()=>true,parseConfigNumericValue:Number,nettoyerNomFlowCfg:String,
        readConfigFieldValueStrict:readConfigFieldValue,appliquerFlowCfgField:noop,
        buildCounterValueField:()=>null,ensureCfgDocsForModule:noop,tr:(_,s)=>s,
        fetchConfigJson:async url=>({ok:true,data:db[decodeURIComponent(url.split('=')[1])]})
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
      // MQTT externe: fields follow the selected port 400, primary first, right below the port select.
      const mqtt = () => area.querySelector('.mqtt-input-fields');
      const mqttData = {mqtt_topic:'',mqtt_key:'',mqtt_timeout_s:180};
      renderConfigFields(area,'io/input/a05',{a05_name:'p',a05_prec:1,a05_unit:'C',binding_port:110,secondary_binding_port:0,
        a05_c0:1,a05_c1:0,secondary_c0:1,secondary_c1:0,...mqttData});
      arrangeInputFields(area,'io/input/a05');
      check(mqtt().hidden,'analog mqtt hidden without port 400');
      set('secondary_binding_port',400);
      check(!mqtt().hidden && mqtt().previousElementSibling===field('secondary_binding_port').closest('.control-row'),'analog secondary');
      set('binding_port',400);
      check(!mqtt().hidden && mqtt().previousElementSibling===field('binding_port').closest('.control-row'),'analog primary first');
      check(Array.from(mqtt().querySelectorAll('[data-key]'),x=>x.dataset.key).join()==='mqtt_topic,mqtt_key,mqtt_timeout_s','analog order');
      renderConfigFields(area,'io/input/i03',{i03_name:'Flow',mode:0,flow_unit:1,counter_reset:0,edge_mode:1,counter_debounce_us:40,
        i03_c0:2,i03_prec:1,i03_active_high:1,i03_pull_mode:0,binding_port:201,secondary_binding_port:0,
        ...mqttData,mqtt_on:'ON',mqtt_off:'OFF'});
      arrangeInputFields(area,'io/input/i03');
      check(mqtt().hidden && field('mqtt_topic').disabled,'digital mqtt hidden without port 400');
      set('binding_port',400);
      check(!mqtt().hidden && !field('mqtt_topic').disabled && mqtt().previousElementSibling===field('binding_port').closest('.control-row'),'digital primary');
      check(Array.from(mqtt().querySelectorAll('[data-key]'),x=>x.dataset.key).join()==='mqtt_topic,mqtt_key,mqtt_on,mqtt_off,mqtt_timeout_s','digital order');
      // Sensor options are linked to the input selected in poollogic/sensors, whatever their name.
      const sensors = db['poollogic/sensors'] = {dis_io_id:192,dis_only_circulating:false,ph_io_id:193,ph_lvl_io_id:68,
        ph_lvl_future:5,ph_only_circulating:false,ph_future:7,psi_io_id:194};
      const order = () => Array.from(area.querySelectorAll('[data-key]'),x=>x.dataset.key).join();
      renderConfigFields(area,'poollogic/sensors',sensors);
      check(order()==='dis_io_id,dis_only_circulating,ph_io_id,ph_future,ph_only_circulating,ph_lvl_io_id,ph_lvl_future,psi_io_id','options below sensors: '+order());
      const input='io/input/analog/a01';
      renderConfigFields(area,input,{a01_name:'pH'});
      arrangeInputFields(area,input);
      insertPoolSections(area,await loadPoolSensorSections(input));
      check(titles().join()==='Variables,PoolLogic' && order()==='a01_name,ph_future,ph_only_circulating','linked options: '+order());
      check(!buildPatchJsonFromFields(area,input).includes('poollogic'),'untouched link');
      field('ph_only_circulating').checked=true;
      const linked=JSON.parse(buildPatchJsonFromFields(area,input))['poollogic/sensors'];
      check(JSON.stringify(linked)==='{"ph_only_circulating":true}','source branch only');
      check((await loadPoolSensorSections('io/input/digital/i04'))[0].data.ph_lvl_future===5,'digital reference');
      check(!(await loadPoolSensorSections('io/input/a02')).length,'sensor without option');
      sensors.ph_io_id=195;
      check(!(await loadPoolSensorSections(input)).length && (await loadPoolSensorSections('io/input/a03')).length===1,'reassigned sensor');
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
