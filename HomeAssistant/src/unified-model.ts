/** Modèle de la carte unique `flowio-card` : une liste ordonnée de sections, chacune réutilisant une carte Flow.io. */
import { normalizeDesign, rejectLegacyPrefix, type Design } from './design';

export type SectionGroup = 'pool' | 'equipment' | 'serial' | 'alarms' | 'history';

export interface SectionDefinition {
  /** Élément personnalisé de la carte réutilisée par la section. */
  tag: string;
  label: string;
  group: SectionGroup;
  icon: string;
}

export const GROUP_LABELS: Record<SectionGroup, { label: string; icon: string }> = {
  pool: { label: 'Piscine', icon: 'mdi:pool' },
  equipment: { label: 'Équipements', icon: 'mdi:tune-variant' },
  serial: { label: 'Appareils RS485', icon: 'mdi:serial-port' },
  alarms: { label: 'Alarmes', icon: 'mdi:bell-alert-outline' },
  history: { label: 'Historique', icon: 'mdi:chart-line' }
};

export const SECTIONS = {
  header: { tag: 'flowio-header-card', label: 'État du bassin (jauges)', group: 'pool', icon: 'mdi:gauge' },
  pool: { tag: 'flowio-pool-card', label: 'Piscine', group: 'pool', icon: 'mdi:pool' },
  modes: { tag: 'flowio-modes-card', label: 'Modes', group: 'pool', icon: 'mdi:cog-outline' },
  status: { tag: 'flowio-status-card', label: 'État système', group: 'pool', icon: 'mdi:chip' },
  link: { tag: 'flowio-link-card', label: 'Lien', group: 'pool', icon: 'mdi:open-in-new' },
  filtration: { tag: 'flowio-filtration-card', label: 'Filtration', group: 'equipment', icon: 'mdi:pump' },
  treatment: { tag: 'flowio-treatment-card', label: 'Traitement', group: 'equipment', icon: 'mdi:flask-outline' },
  equipment: { tag: 'flowio-equipment-card', label: 'Équipements', group: 'equipment', icon: 'mdi:tune-variant' },
  actuator: { tag: 'flowio-actuator-card', label: 'Actionneurs', group: 'equipment', icon: 'mdi:timer-outline' },
  override: { tag: 'flowio-override-card', label: 'Surcharge', group: 'equipment', icon: 'mdi:hand-back-right-outline' },
  probes: { tag: 'flowio-probes-card', label: 'Sondes', group: 'equipment', icon: 'mdi:thermometer' },
  polytropic: { tag: 'flowio-polytropic-card', label: 'PAC Polytropic', group: 'serial', icon: 'mdi:heat-pump-outline' },
  aquagem: { tag: 'flowio-aquagem-card', label: 'AquaGem', group: 'serial', icon: 'mdi:water-pump' },
  alarms: { tag: 'flowio-alarms-card', label: 'Alarmes', group: 'alarms', icon: 'mdi:bell-alert-outline' },
  alarm_detail: { tag: 'flowio-alarm-detail-card', label: 'Gestion des alarmes', group: 'alarms', icon: 'mdi:bell-cog-outline' },
  history: { tag: 'flowio-history-card', label: 'Historique', group: 'history', icon: 'mdi:chart-line' },
  state_history: { tag: 'flowio-state-history-card', label: 'Historique des états', group: 'history', icon: 'mdi:chart-timeline' },
  graph: { tag: 'flowio-graph-card', label: 'Graphique', group: 'history', icon: 'mdi:chart-areaspline' }
} as const satisfies Record<string, SectionDefinition>;

export type SectionType = keyof typeof SECTIONS;
export const SECTION_TYPES = Object.keys(SECTIONS) as SectionType[];
export const SEPARATOR_STYLES = ['solid', 'dashed', 'space'] as const;
export type SeparatorStyle = typeof SEPARATOR_STYLES[number];

export interface CardSection {
  type: SectionType;
  /** Faux : section masquée sans être supprimée. */
  enabled: boolean;
  title?: string;
  icon?: string;
  /** Options propres à la carte réutilisée (dont `controller` et `design`, imposés par la carte unique). */
  config: Record<string, unknown>;
}

export interface SeparatorSection {
  type: 'separator';
  enabled: boolean;
  title?: string;
  icon?: string;
  style: SeparatorStyle;
}

export type UnifiedSection = CardSection | SeparatorSection;

export interface UnifiedConfig {
  title: string;
  controller?: string;
  design: Design;
  /** 0 = automatique (selon la largeur), sinon 1 à 4 colonnes. */
  columns: number;
  sections: UnifiedSection[];
}

export const DEFAULT_SECTIONS: readonly SectionType[] = ['header', 'modes', 'equipment', 'alarms'];

const isRecord = (value: unknown): value is Record<string, unknown> => !!value && typeof value === 'object' && !Array.isArray(value);
const text = (value: unknown, field: string): string | undefined => {
  if (value === undefined || value === null || value === '') return undefined;
  if (typeof value !== 'string') throw new Error(`${field} doit être un texte`);
  return value;
};

export function normalizeSection(input: unknown, index = 0): UnifiedSection {
  if (!isRecord(input)) throw new Error(`sections[${index}] doit être un objet`);
  const enabled = input.enabled === undefined ? true : input.enabled === true;
  if (input.enabled !== undefined && typeof input.enabled !== 'boolean') throw new Error(`sections[${index}].enabled doit être vrai ou faux`);
  const title = text(input.title, `sections[${index}].title`), icon = text(input.icon, `sections[${index}].icon`);
  if (input.type === 'separator') {
    const style = input.style ?? 'solid';
    if (!(SEPARATOR_STYLES as readonly unknown[]).includes(style)) throw new Error(`sections[${index}].style attendu : ${SEPARATOR_STYLES.join(', ')}`);
    return { type: 'separator', enabled, title, icon, style: style as SeparatorStyle };
  }
  if (typeof input.type !== 'string' || !(input.type in SECTIONS)) throw new Error(`sections[${index}].type inconnu : ${String(input.type)}`);
  if (input.config !== undefined && !isRecord(input.config)) throw new Error(`sections[${index}].config doit être un objet`);
  return { type: input.type as SectionType, enabled, title, icon, config: { ...(input.config as Record<string, unknown> | undefined) } };
}

export function normalizeUnifiedConfig(input: unknown): UnifiedConfig {
  const raw = (input ?? {}) as Record<string, unknown>;
  if (!isRecord(raw)) throw new Error('Configuration invalide');
  rejectLegacyPrefix(raw);
  const columns = raw.columns === undefined ? 0 : raw.columns;
  if (typeof columns !== 'number' || !Number.isInteger(columns) || columns < 0 || columns > 4) throw new Error('columns attendu : 0 (auto) à 4');
  if (raw.sections !== undefined && !Array.isArray(raw.sections)) throw new Error('sections doit être une liste');
  const sections = (raw.sections ?? DEFAULT_SECTIONS.map(type => ({ type }))) as unknown[];
  const controller = text(raw.controller, 'controller');
  return {
    title: typeof raw.title === 'string' ? raw.title : 'Flow.io',
    controller,
    design: normalizeDesign(raw.design),
    columns,
    sections: sections.map((section, index) => normalizeSection(section, index))
  };
}

/** Configuration transmise à la carte réutilisée : l'instance et le design viennent toujours de la carte unique. */
export function childConfig(config: UnifiedConfig, section: CardSection): Record<string, unknown> {
  const child: Record<string, unknown> = { ...section.config, design: config.design };
  if (config.controller) child.controller = config.controller; else delete child.controller;
  return child;
}

export function sectionIcon(section: UnifiedSection): string {
  if (section.icon) return section.icon;
  return section.type === 'separator' ? 'mdi:minus' : SECTIONS[section.type].icon;
}

/** Valeur stockée dans le YAML : les champs vides sont omis. */
export function serializeUnifiedConfig(config: UnifiedConfig) {
  return {
    type: 'custom:flowio-card',
    title: config.title,
    ...(config.controller ? { controller: config.controller } : {}),
    design: config.design,
    columns: config.columns,
    sections: config.sections.map(section => {
      const { type, enabled, title, icon } = section;
      const base = { type, ...(enabled ? {} : { enabled }), ...(title ? { title } : {}), ...(icon ? { icon } : {}) };
      if (section.type === 'separator') return { ...base, style: section.style };
      return Object.keys(section.config).length ? { ...base, config: section.config } : base;
    })
  };
}

