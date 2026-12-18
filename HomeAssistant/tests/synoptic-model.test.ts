import { describe, expect, it } from 'vitest';
import { ACCESSORIES, fraction, meterDigits, meterLitres, flowLitresPerMinute, normalizeSynopticConfig, serializeSynopticConfig, showKey, visibleButtons } from '../src/synoptic-model';

describe('synoptique piscine', () => {
  it('tous les accessoires sont affichés par défaut, sauf le compteur d’eau', () => {
    const config = normalizeSynopticConfig({});
    for (const accessory of ACCESSORIES) expect(config.show[accessory.key]).toBe(accessory.key !== 'meter' && accessory.key !== 'filling');
    expect(config.design).toBe('flowio');
    expect(config.type).toBe('custom:flowio-synoptic-card');
  });

  it('lit les pastilles show_* et refuse les valeurs invalides', () => {
    const config = normalizeSynopticConfig({ show_meter: true, show_heater: false, controller: 'dev1' });
    expect(config.show.meter).toBe(true);
    expect(config.show.heater).toBe(false);
    expect(config.controller).toBe('dev1');
    expect(() => normalizeSynopticConfig({ [showKey('ph')]: 'oui' })).toThrow();
    expect(() => normalizeSynopticConfig([])).toThrow();
  });

  it('borne la position d’une valeur dans sa plage', () => {
    expect(fraction(7.4, 6.4, 8.4)).toBeCloseTo(0.5);
    expect(fraction(9, 6.4, 8.4)).toBe(1);
    expect(fraction(1, 6.4, 8.4)).toBe(0);
    expect(fraction(undefined, 0, 1)).toBeUndefined();
    expect(fraction(1, 2, 2)).toBeUndefined();
  });

  it('convertit le total du compteur en litres', () => {
    expect(meterLitres(123456.789, 'L')).toBe(123457);
    expect(meterLitres(123.456, 'm³')).toBe(123456);
    expect(meterLitres(42, '')).toBe(42);
    expect(meterLitres(undefined)).toBeUndefined();
    expect(meterDigits(123456789, 9)).toBe('123456789');
    expect(meterDigits(5, 9)).toBe('000000005');
  });

  it('compose les chiffres du compteur et les boutons visibles', () => {
    expect(meterDigits(123456.7)).toBe('0123456');
    expect(meterDigits(undefined)).toBe('-------');
    expect(meterDigits(12345678)).toBe('2345678');
    expect(visibleButtons(normalizeSynopticConfig({ show_robot: false, show_alerts: false }))).toEqual(['lights', 'settings']);
  });

  it('sérialise à plat et relit la même configuration', () => {
    const config = normalizeSynopticConfig({ show_ph: false, show_meter: true });
    const flat = serializeSynopticConfig(config);
    expect(flat.show).toBeUndefined();
    expect(flat.show_ph).toBe(false);
    expect(flat.show_meter).toBe(true);
    expect(flat.show_orp).toBeUndefined();
    expect(normalizeSynopticConfig(flat).show).toEqual(config.show);
  });

  it('convertit le débit en l/min comme le Nextion', () => {
    expect(flowLitresPerMinute(3, 'm³/h')).toBe(50);
    expect(flowLitresPerMinute(0.18, 'm3/h')).toBe(3);
    expect(flowLitresPerMinute(0.18)).toBe(3);
    expect(flowLitresPerMinute(120, 'l/h')).toBe(2);
    expect(flowLitresPerMinute(42, 'l/min')).toBe(42);
    expect(flowLitresPerMinute(1, 'gpm')).toBeUndefined();
    expect(flowLitresPerMinute(undefined, 'l/min')).toBeUndefined();
  });

  it('entrées du compteur (i01) et du débitmètre (i05) par défaut, réglables', () => {
    const config = normalizeSynopticConfig({});
    expect(config.meter_input).toBe(1);
    expect(config.flow_input).toBe(5);
    expect(normalizeSynopticConfig({ flow_input: 3 }).flow_input).toBe(3);
    expect(() => normalizeSynopticConfig({ flow_input: 16 })).toThrow();
    expect(serializeSynopticConfig(config).flow_input).toBeUndefined();
    expect(serializeSynopticConfig(normalizeSynopticConfig({ flow_input: 3 })).flow_input).toBe(3);
  });
});
