/** Modèle de la carte unique `flowio-card` : une liste ordonnée de sections, chacune réutilisant une carte Flow.io. */
import { normalizeDesign, rejectLegacyPrefix, type Design } from './design';
import { MEASUREMENTS, type Measurement } from './entities';

export type SectionGroup = 'pool' | 'equipment' | 'serial' | 'alarms' | 'system' | 'history';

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
  system: { label: 'Système', icon: 'mdi:chip' },
  history: { label: 'Historique', icon: 'mdi:chart-line' }
};

export const SECTIONS = {
  status: { tag: 'flowio-status-card', label: 'État système', group: 'system', icon: 'mdi:chip' },
  pool_status: { tag: 'flowio-pool-status-card', label: 'État du bassin', group: 'pool', icon: 'mdi:check-circle-outline' },
  synoptic: { tag: 'flowio-synoptic-card', label: 'Synoptique piscine', group: 'pool', icon: 'mdi:pool' },
  link: { tag: 'flowio-link-card', label: 'Lien', group: 'pool', icon: 'mdi:open-in-new' },
  filtration: { tag: 'flowio-filtration-card', label: 'Filtration', group: 'equipment', icon: 'mdi:pump' },
  treatment: { tag: 'flowio-treatment-card', label: 'Traitement', group: 'equipment', icon: 'mdi:flask-outline' },
  actuator: { tag: 'flowio-actuator-card', label: 'Actionneurs', group: 'equipment', icon: 'mdi:timer-outline' },
  override: { tag: 'flowio-override-card', label: 'Forçage', group: 'equipment', icon: 'mdi:hand-back-right-outline' },
  polytropic: { tag: 'flowio-polytropic-card', label: 'Pompe à chaleur (Polytropic, PHNIX, Fairland)', group: 'serial', icon: 'mdi:heat-pump-outline' },
  aquagem: { tag: 'flowio-aquagem-card', label: 'Pompe de filtration (AquaGem, InverPro, Speck, Emaux)', group: 'serial', icon: 'mdi:water-pump' },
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

/** Éléments individuels (un par mesure, entrée ou sortie), affichés par le composant `flowio-element`. */
export const ELEMENT_KINDS = ['measure', 'sensor', 'switch', 'binary', 'value', 'select', 'number', 'meter', 'logo'] as const;
export type ElementKind = typeof ELEMENT_KINDS[number];
export const GAUGE_DISPLAYS = ['arc', 'three_quarter', 'bar', 'value'] as const;
/** Entrées : la valeur seule est l'affichage par défaut (le premier de la liste). */
export const INPUT_DISPLAYS = ['value', 'arc', 'three_quarter', 'bar'] as const;
export const SWITCH_DISPLAYS = ['toggle', 'checkbox', 'button', 'tile', 'status'] as const;
export const BINARY_DISPLAYS = ['status', 'checkbox'] as const;
export const METER_DISPLAYS = ['tile', 'row'] as const;
export const LOGO_DISPLAYS = ['auto', 'light', 'dark'] as const;
export const VALUE_DISPLAYS = ['row', 'tile', 'text'] as const;
export const SELECT_DISPLAYS = ['dropdown', 'segmented'] as const;
export const NUMBER_DISPLAYS = ['box', 'slider', 'stepper'] as const;
export const DISPLAYS: Record<ElementKind, readonly string[]> = {
  measure: GAUGE_DISPLAYS, sensor: INPUT_DISPLAYS, switch: SWITCH_DISPLAYS, binary: BINARY_DISPLAYS, value: VALUE_DISPLAYS, select: SELECT_DISPLAYS, number: NUMBER_DISPLAYS, meter: METER_DISPLAYS, logo: LOGO_DISPLAYS
};
export const DISPLAY_LABELS: Record<string, string> = {
  arc: 'Demi-cercle', three_quarter: '3/4 de cercle', bar: 'Barre', value: 'Valeur seule',
  auto: 'Selon le thème', light: 'Logo clair (texte foncé)', dark: 'Logo sombre (texte clair)', row: 'Ligne (nom et valeur)', text: 'Texte seul', dropdown: 'Liste déroulante', segmented: 'Boutons', box: 'Champ de saisie', slider: 'Curseur', stepper: 'Boutons + et −', toggle: 'Interrupteur', checkbox: 'Case à cocher', button: 'Bouton', tile: 'Tuile', status: 'Pastille d’état'
};

export interface ElementSection {
  type: ElementKind;
  enabled: boolean;
  /** Nom affiché (remplace le nom par défaut). */
  title?: string;
  icon?: string;
  /** Mesure métier (type `measure`). */
  role?: Measurement;
  /** Entité Home Assistant choisie (types `sensor`, `switch`, `binary`). */
  entity?: string;
  display: string;
}

export type UnifiedSection = CardSection | SeparatorSection | ElementSection;

export function isElement(section: UnifiedSection): section is ElementSection {
  return (ELEMENT_KINDS as readonly string[]).includes(section.type);
}
export function isCard(section: UnifiedSection): section is CardSection {
  return section.type !== 'separator' && !isElement(section);
}

export interface UnifiedConfig {
  /** Titre affiché au-dessus des sections ; vide = aucun titre. */
  title: string;
  controller?: string;
  design: Design;
  /** 0 = automatique (selon la largeur), sinon 1 à 4 colonnes. */
  columns: number;
  sections: UnifiedSection[];
}

/** Une carte neuve ne contient que le logo Flow.io. */
export const DEFAULT_SECTIONS: readonly { type: SectionType | 'logo' }[] = [{ type: 'logo' }];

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
  if ((ELEMENT_KINDS as readonly unknown[]).includes(input.type)) {
    const kind = input.type as ElementKind, display = input.display ?? DISPLAYS[kind][0];
    if (typeof display !== 'string' || !DISPLAYS[kind].includes(display)) throw new Error(`sections[${index}].display attendu : ${DISPLAYS[kind].join(', ')}`);
    const role = input.role === undefined ? undefined : input.role, entity = text(input.entity, `sections[${index}].entity`);
    if (kind === 'measure' && !(MEASUREMENTS as readonly unknown[]).includes(role)) throw new Error(`sections[${index}].role attendu : ${MEASUREMENTS.join(', ')}`);
    return { type: kind, enabled, title, icon, display, ...(kind === 'measure' ? { role: role as Measurement } : {}), ...(entity ? { entity } : {}) };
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
  const sections = (raw.sections ?? DEFAULT_SECTIONS.map(section => ({ ...section }))) as unknown[];
  const controller = text(raw.controller, 'controller');
  return {
    title: text(raw.title, 'title') ?? '',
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

const ELEMENT_ICONS: Record<ElementKind, string> = { measure: 'mdi:gauge', sensor: 'mdi:gauge-low', switch: 'mdi:toggle-switch-outline', binary: 'mdi:checkbox-marked-circle-outline', value: 'mdi:text-box-outline', select: 'mdi:form-select', meter: 'mdi:counter', number: 'mdi:numeric', logo: 'mdi:image-outline' };
const MEASURE_ICONS: Record<Measurement, string> = { water_temperature: 'mdi:pool-thermometer', air_temperature: 'mdi:thermometer', ph: 'mdi:flask-outline', orp: 'mdi:water-check-outline', pressure: 'mdi:gauge' };
/** Configuration transmise à `flowio-element` : l'instance et le design viennent toujours de la carte unique. */
export function elementConfig(config: UnifiedConfig, section: ElementSection): Record<string, unknown> {
  return { kind: section.type, display: section.display, role: section.role, entity: section.entity, name: section.title, icon: section.icon, design: config.design, ...(config.controller ? { controller: config.controller } : {}) };
}

export function sectionIcon(section: UnifiedSection): string {
  if (section.icon) return section.icon;
  if (section.type === 'separator') return 'mdi:minus';
  if (isElement(section)) return section.role ? MEASURE_ICONS[section.role] : ELEMENT_ICONS[section.type];
  return SECTIONS[section.type].icon;
}
const MEASURE_LABELS: Record<Measurement, string> = { water_temperature: 'Eau', air_temperature: 'Air', ph: 'pH', orp: 'ORP', pressure: 'Pression' };
export function sectionLabel(section: UnifiedSection): string {
  if (section.type === 'separator') return 'Séparateur';
  if (isElement(section)) return section.role ? MEASURE_LABELS[section.role] : ({ sensor: 'Entrée analogique', switch: 'Sortie', binary: 'Entrée numérique', value: 'Valeur', select: 'Choix (liste)', number: 'Réglage (nombre)', meter: 'Compteur d’eau', logo: 'Logo Flow.io' } as Record<string, string>)[section.type];
  return SECTIONS[section.type].label;
}

/** Valeur stockée dans le YAML : les champs vides sont omis. */
export function serializeUnifiedConfig(config: UnifiedConfig) {
  return {
    type: 'custom:flowio-card',
    ...(config.title ? { title: config.title } : {}),
    ...(config.controller ? { controller: config.controller } : {}),
    design: config.design,
    columns: config.columns,
    sections: config.sections.map(section => {
      const { type, enabled, title, icon } = section;
      const base = { type, ...(enabled ? {} : { enabled }), ...(title ? { title } : {}), ...(icon ? { icon } : {}) };
      if (section.type === 'separator') return { ...base, style: section.style };
      if (isElement(section)) return { ...base, display: section.display, ...(section.role ? { role: section.role } : {}), ...(section.entity ? { entity: section.entity } : {}) };
      return Object.keys(section.config).length ? { ...base, config: section.config } : base;
    })
  };
}

