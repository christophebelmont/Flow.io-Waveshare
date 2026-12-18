// The Web assistant must edit the coefficients of the port actually in use.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const { loadFunctions } = require('./app_function_test_support.cjs');
const source = fs.readFileSync(path.join(__dirname, '../../data/webinterface/app.js'), 'utf8');
const context = vm.createContext({
  tr: (_key, text) => text,
  calibrationFormatNumber: String,
  fetchIoTopology: async () => ({ io_slots: [{ io_id: 192, binding_selection: 'primary' }, { io_id: 193, binding_selection: 'secondary' }] })
});
loadFunctions(source, context, ['calibrationExtractCoeffKeys', 'calibrationFetchBindingSelection', 'calibrationBuildChecks']);
(async () => {
  const data = { a01_c0: 1, a01_c1: 2, secondary_c0: 3, secondary_c1: 4 };
  const keys = async (id) => ({ ...context.calibrationExtractCoeffKeys(data, 'io/input/a01', await context.calibrationFetchBindingSelection(id)) });
  assert.deepEqual(await keys(192), { c0Key: 'a01_c0', c1Key: 'a01_c1' });
  assert.deepEqual(await keys(193), { c0Key: 'secondary_c0', c1Key: 'secondary_c1' });
  assert.throws(() => context.calibrationExtractCoeffKeys({ a01_c0: 1, a01_c1: 2 }, 'x', 'secondary'));
  const slopeTone = (oldC0, newC0) => context.calibrationBuildChecks({ mode: 'two', recommendedSpan: 0, oldC0, newC0, moduleName: 'x' })[0].tone;
  assert.equal(slopeTone(-2.5, -2.6), 'ok'); // External differential pH probe.
  assert.equal(slopeTone(0.96, 0.98), 'ok');
  assert.equal(slopeTone(-2.5, 2.6), 'warn');
  assert.equal(slopeTone(0.96, 0), 'warn');
  console.log('calibration binding: ok');
})().catch((error) => { console.error(error); process.exit(1); });
