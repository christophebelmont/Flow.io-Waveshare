import { describe, expect, it } from 'vitest';
import { defrostStatus, defrostId, operationMode, waterFlowStatus, waterFlowId, compressorFrequencyId, compressorStatus, dataSensorId, deviceMetricId, faultStatus, heaterStatus, nextTarget, normalizeSerialDeviceConfig, numericMetric, numericValue, powerEntity, powerState, reading, setpointEntity, targetAllowed, targetRange, waterTemperatureId, type EntityStates } from '../src/serial-device-model';

describe('Flow.io Polytropic / AquaGem cards', () => {
  it('configures separate default slots, switches and writable number entities', () => {
    const heater = { ...normalizeSerialDeviceConfig({}, 'polytropic'), instance: 'unit_a' };
    const pump = { ...normalizeSerialDeviceConfig({}, 'aquagem'), instance: 'unit_a' };
    expect(heater.device_slot).toBe(7);
    expect(powerEntity(heater)).toBe('switch.unit_a_io_wat_htr');
    expect(setpointEntity(heater)).toBe('number.unit_a_pd7_setpoint');
    expect(pump.device_slot).toBe(0);
    expect(powerEntity(pump)).toBe('switch.unit_a_io_flt_pmp');
    expect(setpointEntity(pump)).toBe('number.unit_a_pd0_setpoint');
    expect(setpointEntity({ ...normalizeSerialDeviceConfig({ device_slot: 5 }, 'aquagem'), instance: 'unit_b' }))
      .toBe('number.unit_b_pd5_setpoint');
  });
  it('uses the firmware metric IDs for Fan1 RPM, ambient, and readbacks', () => {
    expect(deviceMetricId('unit_a',7,29)).toBe('sensor.unit_a_data_429');
    expect(deviceMetricId('unit_a',7,22)).toBe('sensor.unit_a_data_422');
    expect(deviceMetricId('unit_a',7,19)).toBe('sensor.unit_a_data_419');
    expect(deviceMetricId('unit_a',7,20)).toBe('sensor.unit_a_data_420');
    expect(deviceMetricId('unit_a',0,1)).toBe('sensor.unit_a_data_177');
    expect(compressorFrequencyId('unit_a',7)).toBe('sensor.unit_a_data_746');
    expect(waterTemperatureId('unit_a')).toBe('sensor.unit_a_io_wat_tmp');
    expect(dataSensorId('',429)).toBe('sensor.data_429');
  });
  it('never invents readings for missing or unavailable values', () => {
    const states: EntityStates = {
      'sensor.unit_a_data_429': { state:'780', attributes:{} },
      'sensor.unit_a_data_422': { state:'unavailable', attributes:{} },
      'sensor.unit_a_data_177': { state:'0', attributes:{} }
    };
    expect(numericMetric(states,'unit_a',7,29)).toBe(780);
    expect(numericMetric(states,'unit_a',7,22)).toBeUndefined();
    expect(numericMetric(states,'unit_a',0,1)).toBe(0);
    expect(numericValue({state:'unknown',attributes:{}})).toBeUndefined();
    expect(reading(undefined,'tr/min')).toBe('Indisponible');
    expect(reading(780,'tr/min',0)).toContain('tr/min');
  });
  it('validates HA number bounds for setpoint changes', () => {
    const state={state:'1800',attributes:{min:600,max:3000,step:50}};
    const bounds=targetRange(state);
    expect(bounds).toEqual({min:600,max:3000,step:50});
    expect(targetAllowed(bounds,1800)).toBe(true);
    expect(targetAllowed(bounds,3500)).toBe(false);
    expect(nextTarget(1800,1,bounds!)).toBe(1850);
    expect(nextTarget(600,-1,bounds!)).toBe(600);
    expect(targetRange({state:'1800',attributes:{}})).toBeUndefined();
    expect(targetRange({state:'unavailable',attributes:{min:600,max:3000}})).toBeUndefined();
  });
  it('distinguishes requested ON from compressor telemetry', () => {
    const c={...normalizeSerialDeviceConfig({},'polytropic'),instance: 'unit_a'};
    const states: EntityStates={
      [powerEntity(c)]: {state:'on',attributes:{}},
      [compressorFrequencyId('unit_a',7)]: {state:'0',attributes:{}},
      [deviceMetricId('unit_a',7,26)]: {state:'0',attributes:{}}
    };
    expect(heaterStatus(states,c)).toBe('En veille');
    expect(compressorStatus(states,'unit_a',7)).toBe('À l’arrêt');
    expect(faultStatus(states,'unit_a',7)).toBe('Aucun');
    states[compressorFrequencyId('unit_a',7)].state='32';
    expect(heaterStatus(states,c)).toBe('En chauffe');
    expect(compressorStatus(states,'unit_a',7)).toContain('Hz');
    states[powerEntity(c)].state='off';
    expect(heaterStatus(states,c)).toBe('À l’arrêt');
    expect(powerState(states,powerEntity(c))).toBe(false);
  });
  it('lit le mode de fonctionnement, la circulation d\'eau et les codes défaut EAxx', () => {
    const states: EntityStates = {};
    expect(operationMode(states, 'unit_a', 7)).toBe('Indisponible');
    states[deviceMetricId('unit_a', 7, 27)] = { state: '17', attributes: {} };
    expect(operationMode(states, 'unit_a', 7)).toBe('Auto (heat & cool)');
    states[deviceMetricId('unit_a', 7, 27)].state = '23';
    expect(operationMode(states, 'unit_a', 7)).toBe('Heating + Eco');
    states[deviceMetricId('unit_a', 7, 27)].state = '16';
    expect(operationMode(states, 'unit_a', 7)).toBe('Standby');
    expect(waterFlowStatus(states, 'unit_a', 7)).toBe('Indisponible');
    states[waterFlowId('unit_a', 7)] = { state: 'on', attributes: {} };
    expect(waterFlowStatus(states, 'unit_a', 7)).toBe('Oui');
    states[defrostId('unit_a', 7)] = { state: 'off', attributes: {} };
    expect(defrostStatus(states, 'unit_a', 7)).toBe('Non');
    states[deviceMetricId('unit_a', 7, 26)] = { state: '7', attributes: {} };
    expect(faultStatus(states, 'unit_a', 7)).toBe('EA07');
    states[deviceMetricId('unit_a', 7, 26)].state = '400';
    expect(faultStatus(states, 'unit_a', 7)).toBe('Code 400');
  });
  it('affiche l\'interrupteur par défaut, option désactivable', () => {
    expect(normalizeSerialDeviceConfig({}, 'polytropic').show_switch).toBe(true);
    expect(normalizeSerialDeviceConfig({ show_switch: false }, 'polytropic').show_switch).toBe(false);
    expect(() => normalizeSerialDeviceConfig({ show_switch: 'non' }, 'polytropic')).toThrow();
  });
  it('refuses malformed slots, ranges and card types', () => {
    expect(() => normalizeSerialDeviceConfig({device_slot:16},'polytropic')).toThrow();
    expect(() => normalizeSerialDeviceConfig({boost_rpm:-1},'aquagem')).toThrow();
    expect(() => normalizeSerialDeviceConfig({type:'custom:flowio-aquagem-card'},'polytropic')).toThrow();
    expect(() => deviceMetricId('unit_a',-1,29)).toThrow();
  });
});

describe('cadran PAC', () => {
  it('icône de mode et position dans la plage', async () => {
    const { operationModeIcon, dialFraction } = await import('../src/serial-device-model');
    expect(operationModeIcon(undefined)).toBe('mdi:power-sleep');
    expect(operationModeIcon(0)).toBe('mdi:power-sleep');
    expect(operationModeIcon(1)).toBe('mdi:autorenew');
    expect(operationModeIcon(2)).toBe('mdi:brain');
    expect(operationModeIcon(6)).toBe('mdi:rocket-launch-outline');
    expect(operationModeIcon(7)).toBe('mdi:leaf');
    expect(dialFraction(28, { min: 10, max: 40, step: 1 })).toBeCloseTo(0.6);
    expect(dialFraction(50, { min: 10, max: 40, step: 1 })).toBe(1);
    expect(dialFraction(undefined, { min: 10, max: 40, step: 1 })).toBeUndefined();
  });
});

describe('pas de vitesse AquaGem', () => {
  it('50 tr/min par défaut, configurable, imposé à la plage', async () => {
    const { withStep } = await import('../src/serial-device-model');
    expect(normalizeSerialDeviceConfig({}, 'aquagem').speed_step).toBe(50);
    expect(normalizeSerialDeviceConfig({ speed_step: 100 }, 'aquagem').speed_step).toBe(100);
    expect(() => normalizeSerialDeviceConfig({ speed_step: 0 }, 'aquagem')).toThrow();
    const range = withStep({ min: 600, max: 3450, step: 1 }, 50)!;
    expect(nextTarget(1800, 1, range)).toBe(1850);
    expect(nextTarget(1800, -1, range)).toBe(1750);
    expect(nextTarget(3430, 1, range)).toBe(3450);
  });
});

describe('mode de fonctionnement PAC', () => {
  it('options lues sur l’entité select', async () => {
    const { modeOptions } = await import('../src/serial-device-model');
    const state = { state: 'Heating Smart', attributes: { options: ['Standby', 'Auto', 'Heating Smart', 3] } };
    expect(modeOptions(state)).toEqual(['Standby', 'Auto', 'Heating Smart']);
    expect(modeOptions(undefined)).toEqual([]);
  });
});

describe('pompe en % (InverPro IP30S)', () => {
  it('suit l\'unité de l\'entité et garde tr/min pour AquaGem', async () => {
    const { speedUnit, pumpPowerId } = await import('../src/serial-device-model');
    expect(speedUnit({ state: '60', attributes: { unit_of_measurement: '%' } })).toBe('%');
    expect(speedUnit({ state: '1800', attributes: { unit_of_measurement: 'rpm' } })).toBe('tr/min');
    expect(speedUnit(undefined)).toBe('tr/min');
    const c = { ...normalizeSerialDeviceConfig({}, 'aquagem'), instance: 'unit_a' };
    expect(pumpPowerId(c)).toBe('sensor.unit_a_pd0_power');
    expect([c.eco_percent, c.normal_percent, c.boost_percent]).toEqual([40, 60, 100]);
    expect([c.eco_rpm, c.normal_rpm, c.boost_rpm, c.speed_step]).toEqual([1200, 1800, 2700, 50]);
    expect(() => normalizeSerialDeviceConfig({ eco_percent: 101 }, 'aquagem')).toThrow();
  });
});

describe('PAC PHNIX et Fairland', () => {
  it('reconnaît leur télémétrie et nomme les défauts actifs', async () => {
    const { genericHeatPump, heatPumpFaults, telemetryNumber } = await import('../src/serial-device-model');
    expect(genericHeatPump({ fault_water_inlet: false, water_in: 26 })).toBe(false);
    const t = { water_in: 20.5, hp_water_flow: false, hp_high_pressure: false };
    expect(genericHeatPump(t)).toBe(true);
    expect(heatPumpFaults(t)).toBe('Aucun');
    expect(heatPumpFaults({ ...t, hp_water_flow: true, hp_lockout: true })).toBe('Débit d’eau, Verrouillage');
    expect(heatPumpFaults({ hp_water_flow: null })).toBe('Indisponible');
    expect(telemetryNumber(t, 'water_in')).toBe(20.5);
    expect(telemetryNumber({ water_in: null }, 'water_in')).toBeUndefined();
  });
});
