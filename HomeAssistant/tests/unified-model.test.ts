import { describe, expect, it } from 'vitest';
import { childConfig, normalizeUnifiedConfig, serializeUnifiedConfig, SECTIONS, type CardSection } from '../src/unified-model';

describe('carte unique : modèle', () => {
  it('fournit des sections par défaut et un design Flow.io', () => {
    const config = normalizeUnifiedConfig({});
    expect(config.sections.map(s => s.type)).toEqual(['logo']);
    expect(config.design).toBe('flowio');
    expect(config.columns).toBe(0);
  });

  it('accepte toutes les sections et les séparateurs', () => {
    const config = normalizeUnifiedConfig({ sections: [...Object.keys(SECTIONS).map(type => ({ type })), { type: 'separator', style: 'dashed', title: 'Test' }] });
    expect(config.sections).toHaveLength(Object.keys(SECTIONS).length + 1);
  });

  it('rejette les valeurs invalides', () => {
    expect(() => normalizeUnifiedConfig({ columns: 5 })).toThrow();
    expect(() => normalizeUnifiedConfig({ sections: [{ type: 'inconnue' }] })).toThrow();
    expect(() => normalizeUnifiedConfig({ sections: [{ type: 'separator', style: 'x' }] })).toThrow();
    expect(() => normalizeUnifiedConfig({ entity_prefix: 'a' })).toThrow();
  });

  it('impose instance et design à la carte réutilisée', () => {
    const config = normalizeUnifiedConfig({ controller: 'dev1', design: 'standard', sections: [{ type: 'filtration', config: { title: 'F', design: 'flowio', controller: 'x' } }] });
    expect(childConfig(config, config.sections[0] as CardSection)).toEqual({ title: 'F', design: 'standard', controller: 'dev1' });
  });

  it('la configuration sérialisée porte le type de carte', () => {
    expect(serializeUnifiedConfig(normalizeUnifiedConfig({})).type).toBe('custom:flowio-card');
  });

  it('ne remplit pas le titre général : vide = aucun titre', () => {
    expect(normalizeUnifiedConfig({}).title).toBe('');
    expect(normalizeUnifiedConfig({ title: '' }).title).toBe('');
    expect(normalizeUnifiedConfig({ title: 'Piscine' }).title).toBe('Piscine');
    expect(() => normalizeUnifiedConfig({ title: 3 })).toThrow();
    expect(serializeUnifiedConfig(normalizeUnifiedConfig({ title: '' }))).not.toHaveProperty('title');
    expect(serializeUnifiedConfig(normalizeUnifiedConfig({ title: 'Piscine' })).title).toBe('Piscine');
  });

  it('valide les éléments individuels et leurs modes d\'affichage', () => {
    const config = normalizeUnifiedConfig({ sections: [
      { type: 'measure', role: 'pressure' }, { type: 'measure', role: 'ph', display: 'three_quarter' },
      { type: 'sensor', entity: 'sensor.a04', display: 'bar' }, { type: 'switch', entity: 'switch.x', display: 'checkbox' }, { type: 'binary', entity: 'binary_sensor.y' }
    ] });
    expect(config.sections.map(s => (s as { display: string }).display)).toEqual(['arc', 'three_quarter', 'bar', 'checkbox', 'status']);
    expect(() => normalizeUnifiedConfig({ sections: [{ type: 'measure' }] })).toThrow();
    expect(() => normalizeUnifiedConfig({ sections: [{ type: 'switch', display: 'arc' }] })).toThrow();
    expect(serializeUnifiedConfig(config).sections[0]).toEqual({ type: 'measure', display: 'arc', role: 'pressure' });
  });

  it('valide les éléments valeur, choix et réglage', () => {
    const config = normalizeUnifiedConfig({ sections: [{ type: 'value', entity: 'sensor.a' }, { type: 'select', entity: 'select.m', display: 'segmented' }, { type: 'number', entity: 'number.c', display: 'slider' }, { type: 'logo' }] });
    expect(config.sections.map(s => (s as { display: string }).display)).toEqual(['row', 'segmented', 'slider', 'auto']);
    expect(() => normalizeUnifiedConfig({ sections: [{ type: 'number', display: 'toggle' }] })).toThrow();
  });
});

it('une entrée analogique s’affiche en valeur seule par défaut, une mesure en demi-cercle', () => {
  const config = normalizeUnifiedConfig({ sections: [{ type: 'sensor', entity: 'sensor.a04' }, { type: 'measure', role: 'ph' }] });
  expect(config.sections.map(section => (section as { display: string }).display)).toEqual(['value', 'arc']);
});

it('le compteur d’eau est un élément sans entité, en tuile par défaut', () => {
  const config = normalizeUnifiedConfig({ sections: [{ type: 'meter' }, { type: 'meter', display: 'row' }] });
  expect(config.sections.map(section => (section as { display: string }).display)).toEqual(['tile', 'row']);
  expect(() => normalizeUnifiedConfig({ sections: [{ type: 'meter', display: 'arc' }] })).toThrow();
});
