'use strict';
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const http = require('node:http');
const { chromium } = require('playwright');
const { project, loadDialog, installDialog } = require('./runtime_action_dialog_test_support.cjs');
const entry = loadDialog('PoolDeviceModule', 5, 2305);
const commands = [];
const devices = [
  { value:0, kind:0, name:'Relais', label:'Relais', deviceId:'pd0' },
  { value:1, kind:1, name:'Pompe paliers', label:'Pompe paliers', deviceId:'pd1', steps:[30,60,100], setpoint:60 },
  { value:2, kind:3, unit:3, name:'Pompe RS485', label:'Pompe RS485', deviceId:'pd2', minimum:1200, maximum:2900, setpoint:1700, observedSetpoint:1700 },
  { value:3, kind:3, unit:2, name:'PAC', label:'PAC', deviceId:'pd3', minimum:5, maximum:40, setpoint:25, observedSetpoint:25,
    mode:0, modes:['Heating Eco','Heating Smart'], telemetry:{water_in:21,ambient:null,defrost:false}, telemetry_units:{water_in:'°C',ambient:'°C'} }
].map(x=>({...x, actualOn:true, desiredOn:true, controllable:true, quality:1,
  running:{day_s:0,week_s:0,month_s:0,total_s:0},injected:{day_ml:0,week_ml:0,month_ml:0,total_ml:0}}));
const server = http.createServer((req,res)=>{
  res.setHeader('Content-Type','application/json');
  if (req.url === entry.displayConfig.actionDialog.optionsUrl) res.end(JSON.stringify({options:devices}));
  else if (req.url === '/api/runtime/action') {
    let body='';req.on('data',chunk=>body+=chunk);req.on('end',()=>{
      const command=Object.fromEntries(new URLSearchParams(body));commands.push(command);
      const device=devices.find(x=>x.value===Number(command.target));
      if(command.action_id==='setpoint') device.setpoint=Number(command.input);
      if(command.action_id==='mode') device.mode=Number(command.input);
      res.end('{"ok":true}');
    });
  } else { res.setHeader('Content-Type','text/html');res.end('<html><body><div class="status-card"><h3>Équipements</h3></div></body></html>'); }
});
(async()=>{
  await new Promise(resolve=>server.listen(0,'127.0.0.1',resolve));
  const browser=await chromium.launch({headless:true,...(process.env.FLOWIO_TEST_BROWSER?{executablePath:process.env.FLOWIO_TEST_BROWSER}:{})});
  try {
    const page=await browser.newPage();const errors=[];page.on('pageerror',e=>errors.push(e.message));
    await page.goto(`http://127.0.0.1:${server.address().port}`);
    await page.evaluate(()=>{
      window.testState={invalidations:0,refreshes:[]};
      window.fetchWithBusyRetry=(url,options)=>fetch(url,options);
      window.fetchOkJson=async url=>(await fetch(url)).json();
    });
    await installDialog(page,entry);
    await page.locator('.status-card button').click();
    await page.waitForSelector('.runtime-setpoint select');
    const steps=page.locator('.runtime-setpoint select').first();
    assert.deepEqual(await steps.locator('option').allTextContents(),['30','60','100']);
    await steps.selectOption('100');
    await steps.locator('xpath=ancestor::div[contains(@class,"runtime-setpoint-field")]').locator('button').click();
    await page.waitForFunction(()=>!document.querySelector('.runtime-setpoint select').disabled);
    assert.equal(commands[0].action_id,'setpoint');assert.equal(commands[0].target,'1');assert.equal(commands[0].input,'100');
    const continuous=page.locator('.runtime-setpoint input').first();
    await continuous.fill('1724');await continuous.dispatchEvent('change');
    await continuous.locator('xpath=ancestor::div[contains(@class,"runtime-setpoint-field")]').locator('button').click();
    await page.waitForFunction(()=>!document.querySelector('.runtime-setpoint input').disabled);
    assert.equal(commands[1].target,'2');assert.equal(commands[1].input,'1724');
    assert.equal(await continuous.locator('..').locator('.runtime-setpoint-prefix').textContent(), '1700→');
    const mode=page.locator('.runtime-setpoint select').last();
    assert.deepEqual(await mode.locator('option').allTextContents(),['Heating Eco','Heating Smart']);
    await mode.selectOption('1');
    await page.waitForFunction(()=>Array.from(document.querySelectorAll('.runtime-setpoint select:not([hidden])')).every(input=>!input.disabled));
    assert.equal(commands[2].action_id,'mode');assert.equal(commands[2].target,'3');assert.equal(commands[2].input,'1');
    const telemetry=page.locator('.runtime-setpoint details');
    await telemetry.locator('summary').click();
    assert.match(await telemetry.textContent(), /21 °C/);
    assert.match(await telemetry.textContent(), /—/);
    // The configuration form must commit a complete serial object on mode change.
    const app=fs.readFileSync(path.join(project,'data/webinterface/app.js'),'utf8');
    const editor='const nettoyerNomFlowCfg = value => String(value); const flowCfgPoolDeviceOptions = [];'+
      app.slice(app.indexOf('    function setRuntimeActionAttribute('),app.indexOf('    function buildRuntimeActionCell('))+
      app.slice(app.indexOf('    function dependencyMaskSlotFromModule('),app.indexOf('    function dependencyMaskTriggerSummary('))+
      app.slice(app.indexOf('    let flowCfgOutputOptions ='),app.indexOf('    function renderConfigFields('))+
      app.slice(app.indexOf('    function arrangeRobotDays('),app.indexOf('    function flowCfgIoOutputSlotIndex('));
    const result=await page.evaluate(code=>{
      const script=document.createElement('script');script.textContent=code;document.body.appendChild(script);
      const view=buildPoolDriverEditor('{"kind":0,"outputs":[0]}','pdm/pd0');document.body.appendChild(view.element);
      const kind=view.element.querySelector('select');kind.value='3';kind.dispatchEvent(new Event('change'));
      const pending=JSON.parse(view.input.value);
      const missingModel=!!view.input.dataset.validationError;
      const selectModel=value=>{
        const model=view.element.querySelector('select[required]');
        model.value=value;model.dispatchEvent(new Event('change'));
        return JSON.parse(view.input.value);
      };
      const pump=selectModel('1');
      const inverPro=['3','4','5','6','7','8'].map(selectModel);
      const pac=selectModel('2');
      const restored=buildPoolDriverEditor(JSON.stringify(pac));document.body.appendChild(restored.element);
      const legacy=buildPoolDriverEditor('{"kind":3,"serial":{"address":170,"protocol":1}}');
      document.body.appendChild(legacy.element);
      return {pending,missingModel,pump,pac,inverPro,labels:Array.from(view.element.querySelectorAll('label')).map(x=>x.firstChild.textContent),
        restored:restored.element.querySelector('select[required]').value,
        legacyRequiresSelection:!!legacy.input.dataset.validationError};
    },editor);
    assert.equal(result.pending.kind,3);assert.equal(result.pending.serial.model,0);
    assert.equal(result.missingModel,true);
    assert.deepEqual(result.pump,{kind:3,mirror:true,serial:{model:1}});
    assert.deepEqual(result.inverPro,[3,4,5,6,7,8].map(model=>({kind:3,mirror:true,serial:{model}})));
    assert.deepEqual(result.pac,{kind:3,mirror:true,serial:{model:2}});
    assert.equal(result.restored,'2');assert.equal(result.legacyRequiresSelection,false);
    assert.equal(result.labels.length,4); // ON/OFF, command, grace period, model; no protocol/register controls
    const controls = await page.evaluate(() => {
      const results = [];
      flowCfgOutputOptions = [{id:1,name:'Cascade',analog:false},{id:256,name:'DAC',analog:true,min:0,max:10}];
      for (let slot = 0; slot < 24; ++slot) {
        const container = document.createElement('div');
        const id = 'd'+String(slot).padStart(2,'0');
        const keys = [id+'_name','enabled','depends_on_mask','max_uptime_day_s','retain_on_warm_reboot',id+'_initial_on',
          'driver','binding_port','secondary_binding_port',id+'_active_high',id+'_momentary',id+'_pulse_ms',
          'flow_l_h','requested_rpm','tank_cap_ml','tank_init_ml'];
        const field = key => container.querySelector('[data-key="'+key+'"]');
        const view = buildPoolDriverEditor('{"kind":3,"serial":{"model":1}}', 'pdm/pd'+slot);
        for (const key of [...keys].reverse()) {
          const row = document.createElement('div');
          row.className='control-row';
          row.innerHTML='<span class="control-label"></span>';
          const input = key==='driver' ? view.input : document.createElement('input');
          input.dataset.key=key;
          row.append(key==='driver' ? view.element : input);
          container.append(row);
        }
        arrangeOutputFields(container,slot);
        results.push(container.querySelectorAll('fieldset.output-group').length===6);
        const relay = container.querySelector('[data-relay]');
        const physical = field('binding_port').closest('fieldset');
        const pulse = field(id+'_momentary');
        const duration = field(id+'_pulse_ms');
        results.push(!relay.checked && physical.hidden && pulse.disabled && duration.disabled);
        relay.checked=true; relay.dispatchEvent(new Event('change'));
        results.push(!physical.hidden && !!view.input.dataset.validationError);
        field('binding_port').value='4';
        field('binding_port').dispatchEvent(new Event('change'));
        results.push(pulse.disabled && !view.input.dataset.validationError);
        field('secondary_binding_port').value='5';
        field('secondary_binding_port').dispatchEvent(new Event('change'));
        results.push(!pulse.disabled && duration.disabled);
        pulse.checked=true; pulse.dispatchEvent(new Event('input'));
        results.push(!duration.disabled);
        results.push([...container.querySelectorAll('[data-key]')].every((node,i)=>node.dataset.key===keys[i]));
        results.push(!!view.input.dataset.validationError);
        pulse.checked=false; pulse.dispatchEvent(new Event('input'));
        results.push(JSON.parse(view.input.value).mirror===true);
        const kind=view.element.querySelector('select');
        kind.value='0'; kind.dispatchEvent(new Event('change'));
        results.push(JSON.parse(view.input.value).outputs[0]===slot && !view.element.querySelector('[data-mirror]'));
        kind.value='2'; kind.dispatchEvent(new Event('change'));
        results.push(view.element.settings.textContent.includes('DAC') && !view.element.settings.textContent.includes('Cascade'));
        kind.value='4'; kind.dispatchEvent(new Event('change'));
        results.push(!!view.input.dataset.validationError && !physical.hidden);
        for (const [key,value] of Object.entries({command_topic:'pump/set',state_topic:'pump/state',on:'{"state":"ON"}',state_key:'state'})) {
          const input=container.querySelector('[data-mqtt="'+key+'"]');
          input.value=value; input.dispatchEvent(new Event('input'));
        }
        results.push(!view.input.dataset.validationError && JSON.parse(view.input.value).mirror===true);
        relay.checked=false; relay.dispatchEvent(new Event('change'));
        results.push(physical.hidden && !JSON.parse(view.input.value).mirror && JSON.parse(view.input.value).mqtt.on==='{"state":"ON"}');
      }
      return results;
    });
    assert(controls.every(Boolean), 'All digital outputs follow ordering, port, pulse and mirror rules');
    await page.addStyleTag({path:path.join(project,'data/webinterface/app-core.css')});
    await page.evaluate(()=>{
      document.querySelector('dialog[open]')?.close();
      flowCfgPoolDeviceOptions.push({value:0,name:'Filtration Pump',kind:3,unit:3,readback:true},
        {value:7,name:'Water Heater',kind:3,unit:2,readback:false});
      const driver=buildPoolDriverEditor('{"kind":3,"serial":{"model":1}}','pdm/pd3');
      const rules=document.createElement('div');
      rules.className='output-rules';
      rules.style.cssText='width:780px;max-width:100%;background:white';
      document.body.prepend(rules);
      driver.element.dependencyControls(rules,129);
      window.readRules=()=>JSON.parse(driver.input.value).dependencies;
    });
    const rules=page.locator('.output-rules');
    const switches=rules.getByRole('switch');
    assert.equal(await switches.count(),2);
    assert(await switches.nth(1).isDisabled());
    await switches.first().check();
    assert.equal((await page.evaluate(()=>window.readRules()))[0][2],true);
    assert((await rules.boundingBox()).height<120);
    await page.setViewportSize({width:375,height:720});
    assert(await rules.evaluate(el=>el.scrollWidth<=el.clientWidth));
    const calendar = await page.evaluate(()=>{
      const panel=document.createElement('div');
      for(let d=7; d>=1; d--){
        const row=document.createElement('div');
        row.className='control-row';
        row.innerHTML='<span class="control-label">Day '+d+'</span><span class="control-help">Help</span><input type="checkbox" data-key="robot_day_'+d+'">';
        panel.append(row);
      }
      const monday=panel.querySelector('[data-key="robot_day_1"]');
      monday.checked=true;
      arrangeRobotDays(panel);
      return [panel.querySelectorAll('.control-help').length,panel.querySelectorAll('.robot-week input').length,
        panel.querySelector('input')===monday,monday.checked,monday.getAttribute('aria-label')];
    });
    assert.deepEqual(calendar,[1,7,true,true,'Day 1']);
    assert.deepEqual(errors,[]);
    console.log('Pool setpoint dialog: discrete, RPM, operating modes, telemetry and configuration editor passed');
  } finally { await browser.close(); await new Promise(resolve=>server.close(resolve)); }
})().catch(err=>{console.error(err);server.close();process.exitCode=1;});
