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
