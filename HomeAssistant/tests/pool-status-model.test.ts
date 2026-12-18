import { expect, it } from 'vitest';
import type { Hass } from '../src/model';
import { normalizePoolStatusConfig, poolStatus, statusDescription } from '../src/pool-status-model';

const hass = (states: Record<string, string>): Hass => ({
  states: Object.fromEntries(Object.entries(states).map(([id, state]) => [id, { state, attributes: {} }])),
  callService: async () => undefined
});
const schedule = { 'sensor.unit_a_pl_flt_start': '10', 'sensor.unit_a_pl_flt_stop': '20' };

it('applique le design Flow.io par défaut et refuse une configuration invalide', () => {
  expect(normalizePoolStatusConfig({}).design).toBe('flowio');
  expect(() => normalizePoolStatusConfig('x')).toThrow();
});

it('déduit l’état depuis les alarmes', () => {
  expect(poolStatus(hass({ 'sensor.unit_a_alm_active_count': '0', 'binary_sensor.unit_a_alm_any_active': 'off' }), 'unit_a')).toEqual({ tone: 'ok', label: 'État normal' });
  expect(poolStatus(hass({ 'sensor.unit_a_alm_active_count': '2' }), 'unit_a')).toEqual({ tone: 'alert', label: 'Alarme en cours' });
  expect(poolStatus(hass({ 'binary_sensor.unit_a_alm_any_active': 'on' }), 'unit_a').tone).toBe('alert');
  expect(poolStatus(hass({}), 'unit_a')).toEqual({ tone: 'unknown', label: 'État indisponible' });
});

it('nomme la première alarme active', () => {
  const states = hass({ 'sensor.unit_a_alm_active_count': '1', 'binary_sensor.unit_a_alm_1000_active': 'off', 'binary_sensor.unit_a_alm_1001_active': 'on' });
  states.states['binary_sensor.unit_a_alm_1000_active'].attributes.friendly_name = 'Flow.io Waveshare pH bas';
  states.states['binary_sensor.unit_a_alm_1001_active'].attributes.friendly_name = 'Flow.io Waveshare Pression basse';
  expect(poolStatus(states, 'unit_a')).toEqual({ tone: 'alert', label: 'Alarme - Pression basse' });
});

it('reprend les phrases de l’interface web pour chaque mode', () => {
  expect(statusDescription(hass({ ...schedule, 'select.unit_a_pl_operating_mode': 'Hiver' }), 'unit_a'))
    .toBe('Hiver : filtration 10:00-20:00 et antigel. Dosages, chauffage, robot et remplissage automatiques suspendus.');
  expect(statusDescription(hass({ 'select.unit_a_pl_operating_mode': 'Manu' }), 'unit_a'))
    .toBe('Manu : commandes manuelles, sans filtration ni régulation automatiques. Les protections restent actives.');
  expect(statusDescription(hass({ ...schedule, 'select.unit_a_pl_operating_mode': 'Auto', 'select.unit_a_pl_modes_dis': 'Electrolyse', 'switch.unit_a_pl_heat_auto': 'on' }), 'unit_a'))
    .toBe('Mode automatique : filtration 10:00-20:00, traitement Électrolyse, chauffage auto.');
});

it('signale les valeurs absentes sans inventer', () => {
  expect(statusDescription(hass({ 'select.unit_a_pl_operating_mode': 'Auto' }), 'unit_a'))
    .toBe('Mode automatique : filtration --:-----:--, traitement Inconnu, chauffage inconnu.');
  expect(statusDescription(hass({ 'select.unit_a_pl_operating_mode': 'unavailable' }), 'unit_a')).toBe('');
  expect(statusDescription(hass({}), 'unit_a')).toBe('');
});
