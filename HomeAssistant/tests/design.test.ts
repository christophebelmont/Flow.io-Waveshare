import { expect, it } from 'vitest';
import { normalizeDesign, designClass, withDesign } from '../src/design';
import { normalizeActuatorConfig } from '../src/actuator-model';
import { normalizeConfig } from '../src/model';
import { normalizeSerialDeviceConfig } from '../src/serial-device-model';
import { normalizeHeaderConfig } from '../src/header-model';

it('design : standard par défaut, flowio accepté, autre refusé', () => {
  expect(normalizeDesign(undefined)).toBe('standard');
  expect(normalizeDesign('flowio')).toBe('flowio');
  expect(() => normalizeDesign('autre')).toThrow('Design attendu');
});

it('chaque famille de carte conserve le design', () => {
  const normalizers = [normalizeActuatorConfig, normalizeConfig, normalizeHeaderConfig, (i: unknown) => normalizeSerialDeviceConfig(i, 'polytropic')];
  for (const normalize of normalizers) {
    expect((normalize({ design: 'flowio' }) as { design: string }).design).toBe('flowio');
    expect((normalize({}) as { design: string }).design).toBe('standard');
    expect(() => normalize({ design: 'x' })).toThrow();
  }
});

it('designClass et withDesign', () => {
  expect(designClass({ design: 'flowio' })).toBe('flowio');
  expect(designClass({ design: 'standard' })).toBe('');
  expect(designClass(undefined)).toBe('');
  expect(withDesign((i: unknown) => ({ a: i }))({ design: 'flowio' }).design).toBe('flowio');
});

import { effectiveScale, userScale } from '../src/gauge-model';
it('échelle : réglage utilisateur > attributs de l’entité > firmware', () => {
  expect(effectiveScale('ph', { min: 6.4, max: 8.4 }, { min: 6.5, max: 8 })).toEqual({ min: 6.5, max: 8 });
  expect(effectiveScale('ph', { min: 6, max: 9 }, { min: 6.5, max: 8 })).toEqual({ min: 6, max: 9 });
  expect(effectiveScale('pressure', undefined, {})).toEqual({ min: 0, max: 1.8 });
  expect(userScale('orp', { max: 800 }, undefined)).toEqual({ min: 350, max: 800 });
  expect(userScale('orp', { max: 100 }, undefined)).toEqual({ min: 350, max: 900 });
  expect(normalizeHeaderConfig({ scales: { ph: { min: 6 } } }).scales).toEqual({ ph: { min: 6 } });
  expect(() => normalizeHeaderConfig({ scales: { ph: { min: 8, max: 6 } } })).toThrow();
});

it('refuse explicitement l’ancien entity_prefix', () => {
  expect(() => normalizeActuatorConfig({ entity_prefix: 'x' })).toThrow('entity_prefix');
  expect(() => normalizeHeaderConfig({ entity_prefix: 'x' })).toThrow('entity_prefix');
});
