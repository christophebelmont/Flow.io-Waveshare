import { withInstance } from './with-instance';
import { expect, it } from 'vitest';
import { FILTRATION_DESCRIPTION, normalizeFiltrationConfig as real_normalizeFiltrationConfig } from '../src/filtration-model';
const normalizeFiltrationConfig = withInstance(real_normalizeFiltrationConfig);

it('applique le titre et la description par défaut', () => {
  const config = normalizeFiltrationConfig({});
  expect(config.title).toBe('Filtration');
  expect(config.description).toBe(FILTRATION_DESCRIPTION);
  expect(config.instance).toBe('unit_a');
});

it('accepte un titre, une description et un préfixe personnalisés', () => {
  const config = normalizeFiltrationConfig({ title: 'Plage', description: 'Perso', instance: '' });
  expect(config).toEqual({ type: 'custom:flowio-filtration-card', design: 'standard', title: 'Plage', description: 'Perso', instance: '' });
});

it('rejette les configurations invalides', () => {
  for (const input of [{ title: '' }, { title: 3 }, { description: 5 }, { instance: 'a.b' }, { grid_options: [] }]) {
    expect(() => normalizeFiltrationConfig(input)).toThrow();
  }
});
