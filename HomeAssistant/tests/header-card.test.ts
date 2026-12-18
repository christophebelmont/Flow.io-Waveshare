import { withInstance } from './with-instance';
import { expect, it } from 'vitest';
import { gaugeLabel, gaugeUnit, normalizeHeaderConfig as real_normalizeHeaderConfig, poolStatus, statusDescription } from '../src/header-model';
import type { Hass } from '../src/model';
const normalizeHeaderConfig = withInstance(real_normalizeHeaderConfig);

const hass = (states: Record<string, string>): Hass => ({
  states: Object.fromEntries(Object.entries(states).map(([id, state]) => [id, { state, attributes: {} }])),
  callService: async () => undefined
});

it('applique le libellé et les jauges Eau · ORP · Air par défaut', () => {
  const config = normalizeHeaderConfig({});
  expect(config.title).toBe('État du bassin');
  expect(config.instance).toBe('unit_a');
  expect(config.measurements).toEqual(['water_temperature', 'air_temperature', 'ph', 'orp', 'pressure']);
  expect(config.status).toBe(true);
});

it('accepte un préfixe vide et déduplique les mesures', () => {
  const config = normalizeHeaderConfig({ instance: '', measurements: ['ph', 'ph', 'pressure'] });
  expect(config.instance).toBe('');
  expect(config.measurements).toEqual(['ph', 'pressure']);
});

it('rejette les mesures et options invalides', () => {
  for (const input of [{ measurements: 'ph' }, { measurements: ['inconnu'] }, { status: 'oui' }, { title: '  ' }, { grid_options: [] }]) {
    expect(() => normalizeHeaderConfig(input)).toThrow();
  }
});

it('choisit le design standard par défaut et accepte le design Flow.io', () => {
  expect(normalizeHeaderConfig({}).design).toBe('flowio');
  expect(normalizeHeaderConfig({ design: 'flowio' }).design).toBe('flowio');
  expect(() => normalizeHeaderConfig({ design: 'autre' })).toThrow();
});

it('conserve grid_options pour les vues Sections', () => {
  expect(normalizeHeaderConfig({ grid_options: { columns: 'full' } }).grid_options).toEqual({ columns: 'full' });
});

it('déduit l’état depuis le nombre d’alarmes et l’alarme globale', () => {
  expect(poolStatus(hass({ 'sensor.unit_a_alm_active_count': '0', 'binary_sensor.unit_a_alm_any_active': 'off' }), 'unit_a')).toEqual({ tone: 'ok', label: 'État normal' });
  expect(poolStatus(hass({ 'sensor.unit_a_alm_active_count': '2' }), 'unit_a')).toEqual({ tone: 'alert', label: 'Alarme en cours' });
  expect(poolStatus(hass({ 'binary_sensor.unit_a_alm_any_active': 'on' }), 'unit_a').tone).toBe('alert');
  expect(poolStatus(hass({}), 'unit_a').tone).toBe('unknown');
});

it('décrit le mode de filtration et le traitement configuré', () => {
  const manual = hass({ 'switch.unit_a_pl_modes_auto': 'off', 'select.unit_a_pl_modes_dis': 'Chlore/Brome' });
  expect(statusDescription(manual, 'unit_a')).toBe('Mode manuel : les automatismes sont suspendus. Traitement configuré : Chlore / Brome.');
  const auto = hass({ 'switch.unit_a_pl_modes_auto': 'on', 'select.unit_a_pl_modes_dis': 'Electrolyse' });
  expect(statusDescription(auto, 'unit_a')).toBe('Filtration automatique active. Traitement configuré : Électrolyse.');
  expect(statusDescription(hass({}), 'unit_a')).toBe('');
});

it('fournit libellés et unités de repli', () => {
  expect(gaugeLabel('water_temperature')).toBe('Eau');
  expect(gaugeUnit('orp', 'mV')).toBe('mV');
  expect(gaugeUnit('orp', undefined)).toBe('mV');
  expect(gaugeUnit('ph', '')).toBe('');
});

it('couleur personnalisée des températures uniquement, valeurs sûres', async () => {
  const { normalizeHeaderConfig } = await import('../src/header-model');
  expect(normalizeHeaderConfig({ colors: { water_temperature: 'teal', air_temperature: '#ff8800' } }).colors).toEqual({ water_temperature: 'teal', air_temperature: '#ff8800' });
  expect(normalizeHeaderConfig({ colors: { water_temperature: '' } }).colors).toBeUndefined();
  expect(() => normalizeHeaderConfig({ colors: { ph: 'red' } })).toThrow();
  expect(() => normalizeHeaderConfig({ colors: { water_temperature: 'red;x:y' } })).toThrow();
});

it('forme des jauges : demi-cercle par défaut, barre au choix', async () => {
  const { normalizeHeaderConfig } = await import('../src/header-model');
  expect(normalizeHeaderConfig({}).gauge_style).toBe('arc');
  expect(normalizeHeaderConfig({ gauge_style: 'bar' }).gauge_style).toBe('bar');
  expect(normalizeHeaderConfig({ gauge_style: 'three_quarter' }).gauge_style).toBe('three_quarter');
  expect(normalizeHeaderConfig({ gauge_style: 'value' }).gauge_style).toBe('value');
  expect(() => normalizeHeaderConfig({ gauge_style: 'rond' })).toThrow();
});
