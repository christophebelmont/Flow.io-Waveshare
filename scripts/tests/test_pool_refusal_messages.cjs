'use strict';
// Real extraction code with the shipped translations: the user reads the exact cause.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const project = path.resolve(__dirname, '../..');
const app = fs.readFileSync(path.join(project, 'data/webinterface/app.js'), 'utf8');
const start = app.indexOf('    function poolRefusalMessage(');
const end = app.indexOf('    function normalizeUpgradeHttpErrorMessage(', start);
assert(start >= 0 && end > start);

function load(locale) {
  const texts = JSON.parse(fs.readFileSync(path.join(project, `data/webinterface/i18n/${locale}.json`), 'utf8')).translations;
  const tr = (key, fallback) => texts[key] || fallback || key;
  return new Function('tr', 'webUiLocale', app.slice(start, end) + '\nreturn extractApiErrorMessage;')(tr, locale);
}
const reply = (err) => ({ ok: false, err: { code: 'InterlockBlocked', where: 'pooldevice.override', ...err } });
const fr = load('fr');
const en = load('en');
assert.equal(fr(reply({ reason: 'pressure_low' }), ''), 'l’alarme de pression basse est enregistrée et n’a pas été réinitialisée');
assert.equal(en(reply({ reason: 'pressure_low' }), ''), 'the low pressure alarm is latched and has not been reset');
assert.equal(fr(reply({ reason: 'dependency_off', device: 'Pompe $& A' }), ''), '« Pompe $& A » est à l’arrêt');
assert.equal(fr(reply({ reason: 'water_too_cold', value: 12.3, limit: 15 }), ''),
  'l’eau est à 12,3 °C, sous le minimum de 15 °C réglé pour l’électrolyseur');
assert.equal(fr(reply({ reason: 'dependency_off', device: 'Filtration', cause: { reason: 'pressure_low' } }), ''),
  '« Filtration » est à l’arrêt : l’alarme de pression basse est enregistrée et n’a pas été réinitialisée');
// Older or newer firmware: the technical code stays visible.
assert.equal(fr(reply({}), ''), 'InterlockBlocked @ pooldevice.override');
assert.equal(fr(reply({ reason: 'future_reason' }), ''), 'InterlockBlocked @ pooldevice.override');
console.log('Pool refusal messages: OK');
