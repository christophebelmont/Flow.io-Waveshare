import { describe, expect, it } from 'vitest';
import { childConfig, normalizeUnifiedConfig, serializeUnifiedConfig, SECTIONS, type CardSection } from '../src/unified-model';

describe('carte unique : modèle', () => {
  it('fournit des sections par défaut et un design Flow.io', () => {
    const config = normalizeUnifiedConfig({});
    expect(config.sections.map(s => s.type)).toEqual(['header', 'modes', 'equipment', 'alarms']);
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
    const config = normalizeUnifiedConfig({ controller: 'dev1', design: 'standard', sections: [{ type: 'header', config: { gauge_style: 'bar', design: 'flowio', controller: 'x' } }] });
    expect(childConfig(config, config.sections[0] as CardSection)).toEqual({ gauge_style: 'bar', design: 'standard', controller: 'dev1' });
  });

  it('la configuration sérialisée porte le type de carte', () => {
    expect(serializeUnifiedConfig(normalizeUnifiedConfig({})).type).toBe('custom:flowio-card');
  });
});
