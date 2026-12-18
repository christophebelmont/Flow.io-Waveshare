import { withDesign } from './design';
import { normalizeController } from './entities';

/** Accessoires du synoptique : clé, libellé et affichage par défaut (le compteur d'eau est facultatif). */
export const ACCESSORIES = [
  { key: 'logo', label: 'Logo Flow.io (coin supérieur gauche)', on: true },
  { key: 'air', label: 'Température extérieure (coin)', on: true },
  { key: 'ph', label: 'Cadran pH', on: true },
  { key: 'orp', label: 'Cadran ORP', on: true },
  { key: 'pressure', label: 'Cadran de pression', on: true },
  { key: 'ph_dosing', label: 'Pompe pH et cuve', on: true },
  { key: 'orp_dosing', label: 'Pompe désinfectant et cuve', on: true },
  { key: 'filtration', label: 'Pompe de filtration', on: true },
  { key: 'heater', label: 'PAC / chauffage', on: true },
  { key: 'meter', label: 'Compteur d’eau', on: false },
  { key: 'filling', label: 'Vanne de remplissage (sous le compteur)', on: false },
  { key: 'lights', label: 'Bouton Éclairage', on: true },
  { key: 'alerts', label: 'Bouton Alertes', on: true },
  { key: 'robot', label: 'Bouton Robot', on: true },
  { key: 'settings', label: 'Bouton Réglages (interface web)', on: true }
] as const;
export type Accessory = typeof ACCESSORIES[number]['key'];

export interface SynopticConfig {
  type: string;
  instance: string;
  controller?: string;
  /** Accessoires affichés. */
  show: Record<Accessory, boolean>;
  /** Entrée numérique du compteur d'eau (0 à 15, 1 par défaut). */
  meter_input: number;
  /** Entrée numérique du débitmètre (0 à 15, 5 par défaut : « Flow Meter » du firmware). */
  flow_input: number;
  /** Capteur de débit à afficher sur l'écran de la pompe, à la place du débit du compteur. */
  flow_entity?: string;
}

export const showKey = (accessory: Accessory) => 'show_' + accessory;

function meterInput(value: unknown, fallback = 1, name = 'meter_input'): number {
  if (value === undefined || value === '') return fallback;
  if (typeof value !== 'number' || !Number.isInteger(value) || value < 0 || value > 15) throw new Error(name + ' doit être un entier de 0 à 15');
  return value;
}

function flowEntity(value: unknown): { flow_entity?: string } {
  if (value === undefined || value === '') return {};
  if (typeof value !== 'string' || !/^sensor\.[a-z0-9_]+$/.test(value)) throw new Error('flow_entity doit être un capteur (sensor.xxx)');
  return { flow_entity: value };
}

function normalizeSynopticBase(input: unknown): SynopticConfig {
  if (!input || typeof input !== 'object' || Array.isArray(input)) throw new Error('Configuration objet attendue');
  const raw = input as Record<string, unknown>;
  const show = {} as Record<Accessory, boolean>;
  for (const accessory of ACCESSORIES) {
    const value = raw[showKey(accessory.key)];
    if (value !== undefined && typeof value !== 'boolean') throw new Error(showKey(accessory.key) + ' doit être vrai ou faux');
    show[accessory.key] = value === undefined ? accessory.on : value;
  }
  return { type: 'custom:flowio-synoptic-card', instance: '', controller: normalizeController(raw.controller), show, meter_input: meterInput(raw.meter_input), flow_input: meterInput(raw.flow_input, 5, 'flow_input'), ...flowEntity(raw.flow_entity) };
}
export const normalizeSynopticConfig = withDesign(normalizeSynopticBase);

/** Position d'une valeur dans une plage, bornée à 0–1. */
export function fraction(value: number | undefined, min: number, max: number): number | undefined {
  if (value === undefined || !Number.isFinite(value) || !(max > min)) return undefined;
  return Math.min(1, Math.max(0, (value - min) / (max - min)));
}

/** Total du compteur en litres : le firmware publie des litres (ou des m³ si l'unité affichée l'indique). */
export function meterLitres(total: number | undefined, unit?: string): number | undefined {
  if (total === undefined || !Number.isFinite(total) || total < 0) return undefined;
  const normalized = (unit ?? '').trim().toLowerCase().replace('³', '3');
  return Math.round(normalized === 'm3' ? total * 1000 : total);
}

/** Chiffres du compteur : partie entière du total, complétée par des zéros (7 chiffres). */
export function meterDigits(total: number | undefined, digits = 7): string {
  if (total === undefined || !Number.isFinite(total) || total < 0) return '-'.repeat(digits);
  return String(Math.floor(total)).padStart(digits, '0').slice(-digits);
}

/** Boutons de la rangée du bas, dans l'ordre d'affichage, limités à ceux qui sont activés. */
export function visibleButtons(config: SynopticConfig): Array<'lights' | 'alerts' | 'robot' | 'settings'> {
  return (['lights', 'alerts', 'robot', 'settings'] as const).filter(button => config.show[button]);
}

/** Forme enregistrée en YAML : cases `show_*` à plat (seules les valeurs différentes du défaut sont écrites). */
export function serializeSynopticConfig(config: SynopticConfig): Record<string, unknown> {
  const { show, meter_input, flow_input, ...rest } = config;
  const flat: Record<string, unknown> = { ...rest };
  if (meter_input !== 1) flat.meter_input = meter_input;
  if (flow_input !== 5) flat.flow_input = flow_input;
  for (const accessory of ACCESSORIES) if (show[accessory.key] !== accessory.on) flat[showKey(accessory.key)] = show[accessory.key];
  return flat;
}

/**
 * Débit en l/min, comme l'écran Nextion (qui convertit le m³/h du firmware en litres par minute entiers).
 * Sans unité publiée, la valeur est supposée en m³/h, l'unité du débit converti Flow.io. Unité inconnue : undefined.
 */
export function flowLitresPerMinute(value: number | undefined, unit?: string): number | undefined {
  if (value === undefined || !Number.isFinite(value) || value < 0) return undefined;
  const normalized = (unit ?? '').trim().toLowerCase().replace('³', '3').replace(/\s+/g, '');
  const perMinute: Record<string, number> = { '': 1000 / 60, 'm3/h': 1000 / 60, 'l/h': 1 / 60, 'm3/min': 1000, 'l/min': 1 };
  const factor = perMinute[normalized];
  return factor === undefined ? undefined : Math.round(value * factor);
}
