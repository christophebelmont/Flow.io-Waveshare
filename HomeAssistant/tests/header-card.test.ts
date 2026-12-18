import { withInstance } from './with-instance';
import { expect, it } from 'vitest';
import { gaugeLabel, gaugeUnit, normalizeHeaderConfig as real_normalizeHeaderConfig } from '../src/header-model';
const normalizeHeaderConfig = withInstance(real_normalizeHeaderConfig);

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
