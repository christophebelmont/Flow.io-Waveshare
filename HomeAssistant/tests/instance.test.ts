import { beforeEach, describe, expect, it } from 'vitest';
import { controllerField, detectInstances, selectInstance } from '../src/instance';
import { entityFor, entityKey, instanceEntries, setRegistryEntities } from '../src/instance-registry';

const device = (id: string, name: string) => ({ id, name });
// L'unique_id suit le contrat firmware (deviceId_objectId) ; l'entity_id, lui, peut être quelconque.
const entity = (entity_id: string, device_id: string, unique_id: string, extra: Record<string, unknown> = {}) =>
  ({ entity_id, device_id, unique_id, platform: 'mqtt', ...extra });
const roles = (device_id: string, named: (object: string) => string) => [
  entity(`sensor.${named('ph')}`, device_id, `${device_id}_io_ph`),
  entity(`sensor.${named('orp')}`, device_id, `${device_id}_io_orp`),
  entity(`switch.${named('pompe')}`, device_id, `${device_id}_io_flt_pmp`),
  entity(`switch.${named('pompe_ph')}`, device_id, `${device_id}_io_ph_pmp`),
  entity(`binary_sensor.${named('alarme')}`, device_id, `${device_id}_alm_any_active`),
  entity(`binary_sensor.${named('al1')}`, device_id, `${device_id}_alm_1_active`)
];

describe('détection des instances Flow.io (par unique_id)', () => {
  const devices = [device('a', 'Flow.io'), device('b', 'Flow.io Lab'), device('c', 'Autre')];
  // Des entity_id qui ne ressemblent pas aux suffixes firmware : la détection ne doit pas en dépendre.
  const entities = [
    ...roles('a', object => `piscine_${object}`), ...roles('b', object => `labo_${object}`),
    entity('sensor.autre_ph', 'c', 'c_io_ph')
  ];

  it('trouve chaque instance sans les mélanger', () => {
    expect(detectInstances(devices, entities).map(item => [item.deviceId, item.instance])).toEqual([['a', 'a'], ['b', 'b']]);
  });
  it('ignore un appareil avec trop peu de rôles et les entités désactivées', () => {
    expect(detectInstances(devices, entities).some(item => item.deviceId === 'c')).toBe(false);
    const disabled = roles('a', object => `x_${object}`).map(item => ({ ...item, disabled_by: 'user' }));
    expect(detectInstances([device('a', 'x')], disabled)).toEqual([]);
  });
  it('ne choisit jamais silencieusement quand plusieurs instances existent', () => {
    const list = detectInstances(devices, entities);
    expect(selectInstance(list)).toBeUndefined();
    expect(selectInstance(list, 'b')?.deviceId).toBe('b');
    expect(selectInstance(list, 'inconnu')).toBeUndefined();
    expect(selectInstance(list.slice(0, 1))?.deviceId).toBe('a');
  });
});

describe('résolution des entités par unique_id', () => {
  beforeEach(() => setRegistryEntities([
    ...roles('a', object => `piscine_${object}`), ...roles('b', object => `labo_${object}`),
    entity('sensor.a_data_429', 'a', 'a_data_429')
  ]));

  it('retrouve l’entity_id courant, quel que soit son nom, dans la bonne instance', () => {
    expect(entityFor('a', 'sensor', 'io_ph')).toBe('sensor.piscine_ph');
    expect(entityFor('b', 'sensor', 'io_ph')).toBe('sensor.labo_ph');
    expect(entityFor('a', 'sensor', 'data_429')).toBe('sensor.a_data_429');
  });
  it('distingue io_ph de io_ph_pmp et reste vide si absent', () => {
    expect(entityFor('a', 'switch', 'io_ph_pmp')).toBe('switch.piscine_pompe_ph');
    expect(entityFor('a', 'sensor', 'io_inconnu')).toBe('');
    expect(entityFor('b', 'sensor', 'data_429')).toBe('');
  });
  it('est vide si l’entité est désactivée', () => {
    setRegistryEntities([entity('sensor.x', 'a', 'a_io_ph', { disabled_by: 'user' }), entity('sensor.y', 'a', 'a_io_orp')]);
    expect(entityFor('a', 'sensor', 'io_ph')).toBe('');
    expect(entityFor('a', 'sensor', 'io_orp')).toBe('sensor.y');
  });
  it('liste les entités d’une instance avec leur unique_id', () => {
    const states = { 'binary_sensor.piscine_al1': {}, 'binary_sensor.labo_al1': {} };
    const entries = instanceEntries('a', states, ['binary_sensor']);
    expect(entries).toEqual([{ entityId: 'binary_sensor.piscine_al1', key: 'a_alm_1_active' }]);
    expect(entityKey('binary_sensor.piscine_al1')).toBe('a_alm_1_active');
  });
  it('garde la construction domaine.préfixe_suffixe pour une instance non enregistrée', () => {
    expect(entityFor('unit_a', 'sensor', 'io_ph')).toBe('sensor.unit_a_io_ph');
    expect(entityFor('', 'sensor', 'io_ph')).toBe('sensor.io_ph');
  });
});

describe('champ instance des éditeurs', () => {
  it('propose uniquement les instances détectées, sinon le sélecteur d’appareil', () => {
    const field = controllerField([{ deviceId: 'a', name: 'Un', instance: 'a' }, { deviceId: 'b', name: 'Deux', instance: 'b' }]);
    expect(field.selector).toEqual({ select: { mode: 'dropdown', options: [{ value: 'a', label: 'Un' }, { value: 'b', label: 'Deux' }] } });
    expect(controllerField([]).selector).toEqual({ device: { integration: 'mqtt' } });
    expect(controllerField(undefined).selector).toEqual({ device: { integration: 'mqtt' } });
  });
});
