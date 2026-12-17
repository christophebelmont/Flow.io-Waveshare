import { describe, expect, it } from 'vitest';
import { detectInstances, selectInstance } from '../src/instance';

const device = (id: string, name: string) => ({ id, name });
const entity = (entity_id: string, device_id: string, extra: Record<string, unknown> = {}) => ({ entity_id, device_id, platform: 'mqtt', ...extra });
const roles = (prefix: string, device_id: string) => [
  entity(`sensor.${prefix}_io_ph`, device_id), entity(`sensor.${prefix}_io_orp`, device_id),
  entity(`switch.${prefix}_io_flt_pmp`, device_id), entity(`binary_sensor.${prefix}_alm_any_active`, device_id)
];

describe('détection des instances Flow.io', () => {
  const devices = [device('a', 'Flow.io'), device('b', 'Flow.io Lab'), device('c', 'Autre')];
  const entities = [...roles('unit_a', 'a'), ...roles('unit_b', 'b'), entity('sensor.autre_io_ph', 'c')];

  it('trouve chaque instance sans les mélanger', () => {
    const list = detectInstances(devices, entities);
    expect(list.map(item => [item.deviceId, item.instance])).toEqual([['a', 'unit_a'], ['b', 'unit_b']]);
  });
  it('ignore un appareil avec trop peu de signatures et les entités désactivées', () => {
    expect(detectInstances(devices, entities).some(item => item.deviceId === 'c')).toBe(false);
    const disabled = roles('unit_a', 'a').map(item => ({ ...item, disabled_by: 'user' }));
    expect(detectInstances([device('a', 'x')], disabled)).toEqual([]);
  });
  it('ne choisit jamais silencieusement quand plusieurs instances existent', () => {
    const list = detectInstances(devices, entities);
    expect(selectInstance(list)).toBeUndefined();
    expect(selectInstance(list, 'b')?.instance).toBe('unit_b');
    expect(selectInstance(list, 'inconnu')).toBeUndefined();
    expect(selectInstance(list.slice(0, 1))?.instance).toBe('unit_a');
  });
  it('rejette un appareil dont les préfixes sont ambigus', () => {
    const mixed = [...roles('un', 'a'), ...roles('deux', 'a')];
    expect(detectInstances([device('a', 'x')], mixed)).toEqual([]);
  });
});

import { controllerField } from '../src/instance';
describe('champ instance des éditeurs', () => {
  it('propose uniquement les instances détectées, sinon le sélecteur d’appareil', () => {
    const field = controllerField([{ deviceId: 'a', name: 'Un', instance: 'unit_a' }, { deviceId: 'b', name: 'Deux', instance: 'unit_b' }]);
    expect(field.selector).toEqual({ select: { mode: 'dropdown', options: [{ value: 'a', label: 'Un' }, { value: 'b', label: 'Deux' }] } });
    expect(controllerField([]).selector).toEqual({ device: { integration: 'mqtt' } });
    expect(controllerField(undefined).selector).toEqual({ device: { integration: 'mqtt' } });
  });
});
