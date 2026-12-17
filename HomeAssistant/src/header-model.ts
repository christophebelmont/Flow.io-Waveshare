import { rejectLegacyPrefix } from './design';
import { entityFor } from './instance-registry';
import { MEASUREMENTS, normalizeController, type Measurement } from './entities';
import { available, type Hass } from './model';
import { modeId } from './modes-model';

export type HeaderDesign = 'standard' | 'flowio';

export interface HeaderConfig {
  type: string;
  title: string;
  instance: string;
  controller?: string;
  measurements: Measurement[];
  status: boolean;
  design: HeaderDesign;
  /** Forme des jauges : demi-cercle (défaut) ou barre horizontale. */
  gauge_style: 'arc' | 'three_quarter' | 'bar' | 'value';
  /** Minimum et/ou maximum d'affichage par jauge ; à défaut, attributs de l'entité puis échelle firmware. */
  scales?: Partial<Record<Measurement, { min?: number; max?: number }>>;
  /** Couleur personnalisée des jauges de température (nom de couleur HA ou #hex). */
  colors?: Partial<Record<'water_temperature' | 'air_temperature', string>>;
  grid_options?: Record<string, unknown>;
}

const DEFAULT_MEASUREMENTS: readonly Measurement[] = ['water_temperature', 'air_temperature', 'ph', 'orp', 'pressure'];

const GAUGE_LABELS: Record<Measurement, string> = {
  water_temperature: 'Eau',
  air_temperature: 'Air',
  orp: 'ORP',
  ph: 'pH',
  pressure: 'Pression'
};

const GAUGE_UNITS: Record<Measurement, string> = {
  water_temperature: '°C',
  air_temperature: '°C',
  orp: 'mV',
  ph: '',
  pressure: ''
};

const TREATMENT_LABELS: Record<string, string> = {
  'Désactivé': 'Désactivé',
  'Chlore/Brome': 'Chlore / Brome',
  'Electrolyse': 'Électrolyse',
  'Oxygène actif': 'Oxygène actif'
};

export type StatusTone = 'ok' | 'alert' | 'unknown';

export interface PoolStatus {
  tone: StatusTone;
  label: string;
}

export function normalizeHeaderConfig(input: unknown): HeaderConfig {
  if (!input || typeof input !== 'object' || Array.isArray(input)) {
    throw new Error('Configuration objet attendue');
  }
  rejectLegacyPrefix(input);
  const raw = input as Record<string, unknown>;
  const title = raw.title ?? 'État du bassin';
  if (typeof title !== 'string' || !title.trim()) throw new Error('Titre invalide');
  const status = raw.status ?? true;
  if (typeof status !== 'boolean') throw new Error('L’état doit être un booléen');
  const supplied = raw.measurements === undefined ? [...DEFAULT_MEASUREMENTS] : raw.measurements;
  if (!Array.isArray(supplied) ||
      supplied.some(value => typeof value !== 'string' || !(MEASUREMENTS as readonly string[]).includes(value))) {
    throw new Error('Choisir les mesures métier proposées');
  }
  const design = raw.design ?? 'flowio';
  if (design !== 'standard' && design !== 'flowio') throw new Error('Design attendu : standard ou flowio');
  const gauge_style = (raw.gauge_style ?? 'arc') as HeaderConfig['gauge_style'];
  if (!['arc', 'three_quarter', 'bar', 'value'].includes(gauge_style)) throw new Error('gauge_style attendu : arc, three_quarter, bar ou value');
  const scales: NonNullable<HeaderConfig['scales']> = {};
  if (raw.scales !== undefined) {
    if (!raw.scales || typeof raw.scales !== 'object' || Array.isArray(raw.scales)) throw new Error('scales doit être un objet');
    for (const [role, value] of Object.entries(raw.scales as Record<string, unknown>)) {
      if (!(MEASUREMENTS as readonly string[]).includes(role)) throw new Error('Mesure inconnue dans scales');
      if (!value || typeof value !== 'object' || Array.isArray(value)) throw new Error('Échelle invalide');
      const { min, max } = value as { min?: unknown; max?: unknown };
      for (const bound of [min, max]) if (bound !== undefined && bound !== null && (typeof bound !== 'number' || !Number.isFinite(bound))) throw new Error('Minimum et maximum doivent être des nombres');
      if (typeof min === 'number' && typeof max === 'number' && max <= min) throw new Error('Le maximum doit être supérieur au minimum');
      const entry: { min?: number; max?: number } = {};
      if (typeof min === 'number') entry.min = min;
      if (typeof max === 'number') entry.max = max;
      if (entry.min !== undefined || entry.max !== undefined) scales[role as Measurement] = entry;
    }
  }
  const colors: NonNullable<HeaderConfig['colors']> = {};
  if (raw.colors !== undefined) {
    if (!raw.colors || typeof raw.colors !== 'object' || Array.isArray(raw.colors)) throw new Error('colors doit être un objet');
    for (const [role, value] of Object.entries(raw.colors as Record<string, unknown>)) {
      if (role !== 'water_temperature' && role !== 'air_temperature') throw new Error('Couleur possible uniquement pour les températures eau et air');
      if (value === undefined || value === null || value === '') continue;
      if (typeof value !== 'string' || !/^(#[0-9a-f]{3,8}|[a-z][a-z-]*)$/i.test(value)) throw new Error('Couleur invalide');
      colors[role] = value;
    }
  }
  const grid_options = raw.grid_options === undefined ? undefined : raw.grid_options;
  if (grid_options !== undefined && (!grid_options || typeof grid_options !== 'object' || Array.isArray(grid_options))) {
    throw new Error('grid_options doit être un objet');
  }
  return {
    type: 'custom:flowio-header-card',
    title,
    instance: '', controller: normalizeController(raw.controller),
    measurements: [...new Set(supplied)] as Measurement[],
    status,
    design,
    gauge_style,
    ...(Object.keys(scales).length ? { scales } : {}),
    ...(Object.keys(colors).length ? { colors } : {}),
    ...(grid_options ? { grid_options: grid_options as Record<string, unknown> } : {})
  };
}

export function gaugeLabel(role: Measurement): string {
  return GAUGE_LABELS[role];
}

export function gaugeUnit(role: Measurement, entityUnit: unknown): string {
  return typeof entityUnit === 'string' && entityUnit ? entityUnit : GAUGE_UNITS[role];
}

export function poolStatus(hass: Hass | undefined, prefix: string): PoolStatus {
  const count = hass?.states[entityFor(prefix, 'sensor', 'alm_active_count')];
  const global = hass?.states[entityFor(prefix, 'binary_sensor', 'alm_any_active')];
  const active = (available(count) && Number(count.state) > 0) || global?.state === 'on';
  if (active) return { tone: 'alert', label: 'Alarme en cours' };
  if (available(count) && Number(count.state) === 0 && global?.state !== 'on') {
    return { tone: 'ok', label: 'État normal' };
  }
  return { tone: 'unknown', label: 'État indisponible' };
}

export function statusDescription(hass: Hass | undefined, prefix: string): string {
  const parts: string[] = [];
  const filtration = hass?.states[modeId(prefix, 'filtration_auto')];
  if (filtration?.state === 'off') parts.push('Mode manuel : les automatismes sont suspendus.');
  else if (filtration?.state === 'on') parts.push('Filtration automatique active.');
  const treatment = hass?.states[modeId(prefix, 'disinfection_type')]?.state;
  if (treatment && TREATMENT_LABELS[treatment]) {
    parts.push(`Traitement configuré : ${TREATMENT_LABELS[treatment]}.`);
  }
  return parts.join(' ');
}
