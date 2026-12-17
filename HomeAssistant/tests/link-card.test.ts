import { expect, it } from 'vitest';
import { normalizeLinkConfig, webAddress } from '../src/link-model';
import { normalizeStatusConfig, OPTIONAL_ITEMS } from '../src/status-model';
import { setDeviceVersions, softwareVersion } from '../src/instance-registry';

it('adresse web : IPv4 valide uniquement', () => {
  expect(webAddress('192.168.1.42')).toBe('http://192.168.1.42');
  expect(webAddress(' 10.0.0.5 ')).toBe('http://10.0.0.5');
  for (const bad of ['', 'unknown', '999.1.1.1', 'javascript:alert(1)', '1.2.3', 'a.b.c.d', undefined, 42]) expect(webAddress(bad)).toBeUndefined();
});
it('configuration de la carte lien', () => {
  expect(normalizeLinkConfig({}).type).toBe('custom:flowio-link-card');
  expect(() => normalizeLinkConfig(null)).toThrow();
});
it('versions : Flow.io (appareil), Nextion et Remote Display facultatifs', () => {
  setDeviceVersions([{ id: 'd1', sw_version: '2026.12.15' }, { id: 'd2' }]);
  expect(softwareVersion('d1')).toBe('2026.12.15');
  expect(softwareVersion('d2')).toBeUndefined();
  const items = normalizeStatusConfig({}).items;
  expect(items).toEqual(expect.arrayContaining(['fw_version', 'nextion_firmware_version', 'nextion_remote_esp32_firmware_version']));
  expect(OPTIONAL_ITEMS).toEqual(['nextion_firmware_version', 'nextion_remote_esp32_firmware_version']);
});
