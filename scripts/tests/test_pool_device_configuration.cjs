const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const root = path.resolve(__dirname, '../..');
const source = fs.readFileSync(path.join(root, 'data/webinterface/app.js'), 'utf8');
function extract(name) {
  let start = source.indexOf('    function ' + name + '(');
  if (start < 0) start = source.indexOf('    async function ' + name + '(');
  assert(start >= 0, name);
  const next = source.slice(start + 1).search(/\n    (?:async )?function /);
  const end = next < 0 ? -1 : start + 1 + next;
  assert(end > start, name);
  return source.slice(start, end);
}
class Element {
  constructor(tag) { this.tag = tag; this.style = {}; this.children = []; this.dataset = {}; this.handlers = {}; }
  appendChild(child) { this.children.push(child); }
  setAttribute() {}
  addEventListener(event, fn) { this.handlers[event] = fn; }
  dispatchEvent() {}
}
const context = vm.createContext({
  document: { createElement: tag => new Element(tag) },
  Event: class {},
  tr: (_key, fallback) => fallback,
  nettoyerNomFlowCfg: value => value.trim(),
  storeConfigFieldInitialValue: () => {},
  isAnchoredPopoverOpenFor: () => false,
  openDependencyMaskPopover: (_trigger, popover) => { context.popover = popover; },
  flowCfgPoolDeviceOptions: Array.from({ length: 24 }, (_, slot) => ({
    value: slot, name: 'Device ' + slot, outputs: [slot], controllable: slot < 8
  }))
});
for (const name of ['poolLogicDeviceSlotRef', 'dependencyMaskSlotFromModule',
  'dependencyMaskOutputRef', 'dependencyMaskOptionLabel', 'dependencyMaskTriggerSummary',
  'updateDependencyMaskTrigger', 'buildDependencyMaskEditor']) {
  vm.runInContext(extract(name), context);
}
for (const currentSlot of [0, 8, 15, 16, 23]) {
  const editor = context.buildDependencyMaskEditor(null, 'depends_on_mask', 0, 'pdm/pd' + currentSlot);
  editor.element.children[0].handlers.click({ preventDefault() {}, stopPropagation() {} });
  const boxes = context.popover.children.map(row => row.children[0]);
  assert.deepEqual(boxes.map(box => Number(box.value)),
    Array.from({ length: 24 }, (_, i) => i).filter(i => i !== currentSlot));
  const target = currentSlot === 23 ? 16 : 23;
  const box = boxes.find(item => Number(item.value) === target);
  box.checked = true;
  box.handlers.change();
  assert.equal(Number(editor.input.value), 1 << target);
  box.checked = false;
  box.handlers.change();
  assert.equal(Number(editor.input.value), 0);
}
// Configuration metadata must hide the standalone PoolDevice branch from the tree.
const manifest = JSON.parse(fs.readFileSync(path.join(root,
  'src/Modules/PoolDeviceModule/text/cfgmods.fr.json'), 'utf8'));
assert.equal(manifest.docs.pdm.hidden, true);
for (const locale of ['fr', 'en']) {
  const catalog = JSON.parse(fs.readFileSync(path.join(root,
    `src/Modules/PoolDeviceModule/text/i18n.${locale}.json`), 'utf8'));
  assert.equal(catalog.translations[manifest.docs.pdm.label_t], 'PoolDevice');
}
console.log('PoolDevice configuration: hidden branch, all 23 valid dependencies, upper mask bits OK.');


// Configuration access must survive a driver change and a fresh browser session.
// The runtime output list is not a configuration-page association.
async function verifyDriverConfigurationAccess() {
  for (const name of ['flowCfgIoOutputSlotIndex', 'flowCfgPdmModuleForIoOutput',
    'loadFlowCfgPdmExtensionData']) vm.runInContext(extract(name), context);
  const calls = [];
  context.ensureFlowCfgPoolDeviceOptions = async () => {
    throw new Error('Configuration access must not depend on physical outputs');
  };
  context.fetchConfigJson = async (url) => {
    calls.push(url);
    return { ok: true, data: { driver: JSON.stringify({ kind: 3, serial: { address: 7 } }) } };
  };
  for (let slot = 0; slot < 24; ++slot) {
    const extension = await context.loadFlowCfgPdmExtensionData(
      'io/output/d' + String(slot).padStart(2, '0'), {});
    assert.equal(extension.module, 'pdm/pd' + slot);
    assert.equal(JSON.parse(extension.data.driver).serial.address, 7);
    assert.equal(calls.at(-1), '/api/flowcfg/module?name=' + encodeURIComponent('pdm/pd' + slot));
  }
  const count = calls.length;
  assert.equal(await context.loadFlowCfgPdmExtensionData('io/input/a00', {}), null);
  assert.equal(calls.length, count);
  context.fetchConfigJson = async () => { throw new Error('offline'); };
  await assert.rejects(context.loadFlowCfgPdmExtensionData('io/output/d00', {}), /offline/);
  console.log('PoolDevice configuration: RS485 access survives restart for all 24 slots.');
}
verifyDriverConfigurationAccess().catch(error => { console.error(error); process.exitCode = 1; });

// Exercise the actual editor without a browser or an MQTT connection.
Object.assign(Element.prototype, {
  append(...children) { this.children.push(...children); },
  add(option) { this.children.push(option); },
  replaceChildren(...children) { this.children = children; },
  setCustomValidity(error) { this.error = error; }
});
Object.defineProperty(Element.prototype, 'validity', {get() {
  const valid = !this.error && (!this.required || !!this.value) &&
    (this.type !== 'number' || (Number(this.value) >= this.min && Number(this.value) <= this.max));
  return {valid};
}});
Object.assign(context, {Option:class {}, TextEncoder, flowCfgOutputOptions:[]});
vm.runInContext(extract('buildPoolDriverEditor'), context);
{
  const help = new Element('span');
  const {element, input} = context.buildPoolDriverEditor('{"kind":0,"outputs":[23]}', 'pdm/pd23', help);
  const [modeLabel, relayLabel] = element.children[1].children;
  const caption = relayLabel.children[1];
  assert.equal(modeLabel.textContent, 'Mode de pilotage');
  assert(relayLabel.hidden && element.children[3].hidden);
  assert.match(help.textContent, /directement/);
  const [mode, toggle] = element.children[1].children.map(label => label.children[0]);
  assert(!toggle.checked);
  mode.value = '4'; mode.handlers.change();
  assert.equal(caption.textContent, 'Utiliser le relais comme témoin de marche');
  assert(!relayLabel.hidden && !element.children[3].hidden);
  toggle.checked = true; toggle.handlers.change();
  assert.match(help.textContent, /MQTT.*confirmation/);
  assert(input.dataset.validationError);
  const fields = Object.fromEntries(element.settings.children.filter(row => row.tag === 'label')
    .map(row => [row.children[0].dataset.mqtt, row.children[0]]));
  const set = (key, value) => { fields[key].value = value; fields[key].handlers.input(); };
  set('command_topic','external/set/');
  assert.equal(JSON.parse(input.value).mqtt.command_topic,'external/set');
  fields.command_topic.handlers.blur();
  assert.equal(fields.command_topic.value,'external/set');
  set('state_topic','///');
  assert(input.dataset.validationError);
  set('state_topic','/external/status//');
  fields.state_topic.handlers.blur();
  assert.equal(fields.state_topic.value,'/external/status');
  set('state_topic','external/set/');
  assert(input.dataset.validationError);
  set('state_topic','external/set');
  assert(input.dataset.validationError);
  set('state_topic','external/+');
  assert(input.dataset.validationError);
  set('state_topic','external/status');
  set('on','{"run":true}'); set('off','{"run":false}');
  set('state_key','run'); set('state_on','true'); set('state_off','false');
  set('timeout_s','0'); assert(input.dataset.validationError);
  set('timeout_s','120'); assert(!input.dataset.validationError);
  const saved = JSON.parse(input.value);
  assert(saved.mirror && saved.kind === 4 && saved.mqtt.timeout_s === 120);
  toggle.checked = false; toggle.handlers.change();
  assert(!JSON.parse(input.value).mirror);
  assert.match(help.textContent, /facultatif/);
  assert.deepEqual(JSON.parse(input.value).mqtt, saved.mqtt);
  assert.equal(element.dataset.physical, 'false');
  mode.value = '0'; mode.handlers.change();
  assert.deepEqual(JSON.parse(input.value), {kind:0, outputs:[23], mqtt:saved.mqtt});
  const reopened = context.buildPoolDriverEditor(input.value, 'pdm/pd23', help);
  const selector = reopened.element.children[1].children[0].children[0];
  selector.value = '4'; selector.handlers.change();
  assert.deepEqual(JSON.parse(reopened.input.value).mqtt, saved.mqtt);
  console.log('MQTT: topics, JSON, timeout, implicit mirror and relay restoration OK.');
}
