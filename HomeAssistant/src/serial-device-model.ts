import { withDesign } from './design';
import { entityFor } from './instance-registry';
/** Shared HA entity mappings and safe setpoint validation for RS485 cards. */
export type SerialCardKind = 'polytropic' | 'aquagem';
export type EntityState = { state: string; attributes: Record<string, unknown> };
export type EntityStates = Record<string, EntityState>;
export interface SerialDeviceCardConfig {
  type: string; title: string; instance: string; controller?: string; device_slot: number;
  power_entity: string; setpoint_entity: string;
  eco_rpm: number; normal_rpm: number; boost_rpm: number;
  /** Pas de réglage de la vitesse AquaGem (tr/min) pour − / + et le curseur. */
  speed_step: number;
  /** Préréglages des pompes pilotées en % (InverPro IP30S) ; leur pas vient de l'entité. */
  eco_percent: number; normal_percent: number; boost_percent: number;
  /** Interrupteur marche/arrêt affiché dans l'en-tête (oui par défaut). */
  show_switch: boolean;
  grid_options?: Record<string, unknown>;
}
function object(input: unknown): Record<string, unknown> {
  if (!input || typeof input !== 'object' || Array.isArray(input)) throw Error('Configuration objet attendue');
  return input as Record<string, unknown>;
}
function label(value: unknown, fallback: string): string {
  if (value === undefined) return fallback;
  if (typeof value !== 'string') throw Error('Champ texte invalide');
  return value.trim();
}
function bool(value: unknown): boolean {
  if (typeof value !== 'boolean') throw Error('Vrai ou faux attendu');
  return value;
}
function int(value: unknown, fallback: number, min: number, max: number): number {
  const n = value === undefined ? fallback : value;
  if (typeof n !== 'number' || !Number.isInteger(n) || n < min || n > max)
    throw Error('Entier attendu entre ' + min + ' et ' + max);
  return n;
}
function normalizeSerialDeviceConfigBase(input: unknown, kind: SerialCardKind): SerialDeviceCardConfig {
  const raw = object(input);
  const type = 'custom:flowio-' + kind + '-card';
  if (raw.type !== undefined && raw.type !== type) throw Error('Type de carte attendu : ' + type);
  const controller = label(raw.controller, '') || undefined;
  const device_slot = int(raw.device_slot, kind === 'polytropic' ? 7 : 0, 0, 15);
  const title = label(raw.title, kind === 'polytropic' ? 'PAC Polytropic' : 'Pompe de filtration AquaGem');
  if (!title) throw Error('Titre obligatoire');
  const grid_options = raw.grid_options;
  if (grid_options !== undefined &&
      (!grid_options || typeof grid_options !== 'object' || Array.isArray(grid_options)))
    throw Error('grid_options doit être un objet');
  return {
    type, title, instance: '', ...(controller ? { controller } : {}), device_slot,
    power_entity: label(raw.power_entity, ''),
    setpoint_entity: label(raw.setpoint_entity, ''),
    show_switch: raw.show_switch === undefined ? true : bool(raw.show_switch),
    eco_rpm: int(raw.eco_rpm, 1200, 1, 65535),
    normal_rpm: int(raw.normal_rpm, 1800, 1, 65535),
    boost_rpm: int(raw.boost_rpm, 2700, 1, 65535),
    speed_step: int(raw.speed_step, 50, 1, 1000),
    eco_percent: int(raw.eco_percent, 40, 1, 100),
    normal_percent: int(raw.normal_percent, 60, 1, 100),
    boost_percent: int(raw.boost_percent, 100, 1, 100),
    ...(grid_options === undefined ? {} : { grid_options: grid_options as Record<string, unknown> })
  };
}
/** Entité marche/arrêt : surcharge de la configuration, sinon déduite de l'instance détectée. */
export function powerEntity(c: SerialDeviceCardConfig): string {
  return c.power_entity || entityFor(c.instance, 'switch', 'io_' + (c.type.includes('polytropic') ? 'wat_htr' : 'flt_pmp'));
}
export function setpointEntity(c: SerialDeviceCardConfig): string {
  return c.setpoint_entity || entityFor(c.instance, 'number', 'pd' + c.device_slot + '_setpoint');
}
/** Sélecteur de mode de fonctionnement publié par Flow.io (options = libellés configurés dans le firmware). */
export function modeEntity(c: SerialDeviceCardConfig): string {
  return entityFor(c.instance, 'select', 'pd' + c.device_slot + '_mode');
}
export function modeOptions(state: EntityState | undefined): string[] {
  const options = state?.attributes.options;
  return Array.isArray(options) ? options.filter((o): o is string => typeof o === 'string') : [];
}
export function dataSensorId(prefix: string, id: number): string {
  return entityFor(prefix, 'sensor', 'data_' + id);
}
/** Flow.io legacy equipment IDs: metrics 0..31 at 176 + slot*32. */
export function deviceMetricId(prefix: string, slot: number, offset: number): string {
  if (!Number.isInteger(slot) || slot < 0 || slot > 15 ||
      !Number.isInteger(offset) || offset < 0 || offset > 31) throw Error('Index de métrique invalide');
  return dataSensorId(prefix, 176 + slot * 32 + offset);
}
/** Extended metric #34, compressor frequency: ID 690 + slot*8. */
export function compressorFrequencyId(prefix: string, slot: number): string {
  if (!Number.isInteger(slot) || slot < 0 || slot > 15) throw Error('Index équipement invalide');
  return dataSensorId(prefix, 690 + slot * 8);
}
export function waterTemperatureId(prefix: string): string {
  return entityFor(prefix, 'sensor', 'io_wat_tmp');
}
export function numericValue(state: EntityState | undefined): number | undefined {
  if (!state || ['unknown', 'unavailable', 'none', ''].includes(state.state.trim().toLowerCase()))
    return undefined;
  const n = Number(state.state);
  return Number.isFinite(n) ? n : undefined;
}
export function numericMetric(states: EntityStates, prefix: string, slot: number, offset: number) {
  return numericValue(states[deviceMetricId(prefix, slot, offset)]);
}
export function reading(value: number | undefined, unit: string, decimals = 1): string {
  if (value === undefined) return 'Indisponible';
  return new Intl.NumberFormat('fr-FR', { maximumFractionDigits: decimals }).format(value) +
    (unit ? ' ' + unit : '');
}
export type TargetRange = { min: number; max: number; step: number };
export function targetRange(state: EntityState | undefined): TargetRange | undefined {
  if (!state || numericValue(state) === undefined) return undefined;
  const min = Number(state.attributes.min), max = Number(state.attributes.max),
    providedStep = Number(state.attributes.step);
  if (!Number.isFinite(min) || !Number.isFinite(max) || min >= max) return undefined;
  return { min, max, step: Number.isFinite(providedStep) && providedStep > 0 ? providedStep : 1 };
}
/** Unité de vitesse publiée par Flow.io pour la pompe : % (InverPro) ou tr/min (AquaGem). */
export function speedUnit(state: EntityState | undefined): '%' | 'tr/min' {
  return state?.attributes.unit_of_measurement === '%' ? '%' : 'tr/min';
}
/** Puissance électrique, publiée seulement par les pompes qui la mesurent. */
export function pumpPowerId(c: SerialDeviceCardConfig): string {
  return entityFor(c.instance, 'sensor', 'pd' + c.device_slot + '_power');
}
/** Capteur de diagnostic de l'appareil : ses attributs sont la télémétrie complète publiée par Flow.io. */
export function diagnosticsId(c: SerialDeviceCardConfig): string {
  return entityFor(c.instance, 'sensor', 'pd' + c.device_slot + '_diagnostics');
}
export function telemetry(states: EntityStates, c: SerialDeviceCardConfig): Record<string, unknown> {
  return states[diagnosticsId(c)]?.attributes ?? {};
}
/** PAC PHNIX ou Fairland : leurs défauts sont publiés sous les clés `hp_…` (la Polytropic n'en a aucune). */
export function genericHeatPump(t: Record<string, unknown>): boolean {
  return Object.keys(t).some(key => key.startsWith('hp_'));
}
const HEAT_PUMP_FAULTS: Record<string, string> = {
  hp_water_flow: 'Débit d’eau', hp_high_pressure: 'Haute pression', hp_low_pressure: 'Basse pression',
  hp_sensor_water_in: 'Sonde entrée d’eau', hp_sensor_water_out: 'Sonde sortie d’eau', hp_sensor_ambient: 'Sonde ambiante',
  hp_sensor_coil: 'Sonde échangeur', hp_sensor_suction: 'Sonde aspiration', hp_sensor_discharge: 'Sonde refoulement',
  hp_sensor_other: 'Autre sonde', hp_compressor_overcurrent: 'Surintensité compresseur', hp_antifreeze: 'Antigel',
  hp_discharge_temperature: 'Refoulement trop chaud', hp_delta_t: 'Écart entrée/sortie', hp_lockout: 'Verrouillage',
  hp_inverter: 'Variateur', hp_power: 'Électronique de puissance', hp_fan: 'Ventilateur', hp_phase: 'Phases',
  hp_supply: 'Alimentation', hp_outlet_temperature: 'Température de sortie', hp_overheat: 'Surchauffe',
  hp_ambient_range: 'Température extérieure', hp_communication: 'Communication interne', hp_memory: 'Mémoire'
};
/** Défauts actifs d'une PAC PHNIX ou Fairland, en clair. */
export function heatPumpFaults(t: Record<string, unknown>): string {
  const keys = Object.keys(t).filter(key => key.startsWith('hp_'));
  if (!keys.length || keys.some(key => typeof t[key] !== 'boolean')) return 'Indisponible';
  const active = keys.filter(key => t[key] === true).map(key => HEAT_PUMP_FAULTS[key] ?? key);
  return active.length ? active.join(', ') : 'Aucun';
}
export function telemetryNumber(t: Record<string, unknown>, key: string): number | undefined {
  const value = t[key];
  return typeof value === 'number' && Number.isFinite(value) ? value : undefined;
}
/** Plage de vitesse avec le pas imposé par la configuration (au lieu de celui de l'entité). */
export function withStep(range: TargetRange | undefined, step: number): TargetRange | undefined {
  return range && { ...range, step };
}
export function targetAllowed(range: TargetRange | undefined, value: number): boolean {
  return !!range && Number.isFinite(value) && value >= range.min && value <= range.max;
}
export function nextTarget(current: number, direction: -1 | 1, range: TargetRange): number {
  return Math.round(Math.max(range.min, Math.min(range.max, current + direction * range.step)) * 1000) / 1000;
}
export function powerState(states: EntityStates, entity: string): boolean | undefined {
  const value = states[entity]?.state;
  return value === 'on' ? true : value === 'off' ? false : undefined;
}
export function compressorStatus(states: EntityStates, prefix: string, slot: number): string {
  const hz = numericValue(states[compressorFrequencyId(prefix, slot)]);
  return hz === undefined ? 'Indisponible' : hz > 0 ?
    'En marche · ' + reading(hz, 'Hz') : 'À l’arrêt';
}
export function heaterStatus(states: EntityStates, c: SerialDeviceCardConfig): string {
  const on = powerState(states, powerEntity(c));
  if (on === undefined) return 'État indisponible';
  if (!on) return 'À l’arrêt';
  const t = telemetry(states, c);
  const hz = numericValue(states[compressorFrequencyId(c.instance, c.device_slot)]) ??
    (typeof t.compressor_running === 'boolean' ? (t.compressor_running ? 1 : 0) : telemetryNumber(t, 'compressor_frequency'));
  return hz === undefined ? 'Marche demandée' : hz > 0 ? 'En chauffe' : 'En veille';
}
/** Code défaut compresseur (registre 523) : 1 à 19 → EA01 à EA19, 0 → Aucun. */
export function faultStatus(states: EntityStates, prefix: string, slot: number): string {
  const fault = numericMetric(states, prefix, slot, 26);
  if (fault === undefined) return 'Indisponible';
  if (fault === 0) return 'Aucun';
  return Number.isInteger(fault) && fault >= 1 && fault <= 19 ? 'EA' + String(fault).padStart(2, '0') : 'Code ' + fault;
}
/** Mode de fonctionnement Polytropic : registre 1000, bits 0 à 3. */
export const OPERATION_MODES = ['Standby', 'Auto (heat & cool)', 'Cooling + Smart', 'Cooling + Boost', 'Cooling + Eco', 'Heating + Smart', 'Heating + Boost', 'Heating + Eco'] as const;
/** Mot de commande (métrique 27 = registre 1000) : le mode est dans les 4 bits de poids faible. */
export function operationMode(states: EntityStates, prefix: string, slot: number): string {
  const word = numericMetric(states, prefix, slot, 27);
  if (word === undefined || !Number.isInteger(word) || word < 0) return 'Indisponible';
  return OPERATION_MODES[word & 0x0f] ?? 'Mode ' + (word & 0x0f);
}
/** Index du mode (bits 0 à 3 du registre 1000), undefined si la valeur n'est pas diffusée. */
export function operationModeIndex(states: EntityStates, prefix: string, slot: number): number | undefined {
  const word = numericMetric(states, prefix, slot, 27);
  return word === undefined || !Number.isInteger(word) || word < 0 ? undefined : word & 0x0f;
}
/** Icône du mode : veille, auto, puis Smart / Boost / Eco (chaud ou froid). */
export function operationModeIcon(index: number | undefined): string {
  if (index === undefined || index === 0) return 'mdi:power-sleep';
  if (index === 1) return 'mdi:autorenew';
  return ['mdi:brain', 'mdi:rocket-launch-outline', 'mdi:leaf'][(index - 2) % 3];
}
/** Position (0 à 1) d'une valeur dans la plage de la consigne. */
export function dialFraction(value: number | undefined, range: TargetRange | undefined): number | undefined {
  if (value === undefined || !range) return undefined;
  return Math.max(0, Math.min(1, (value - range.min) / (range.max - range.min)));
}
/** Interrupteur de débit d'eau (mot 0, bit 3) : métrique booléenne 10. */
export function waterFlowId(prefix: string, slot: number): string {
  return entityFor(prefix, 'binary_sensor', 'data_' + (176 + slot * 32 + 10));
}
export function waterFlowStatus(states: EntityStates, prefix: string, slot: number): string {
  return yesNo(states[waterFlowId(prefix, slot)]?.state);
}
/** Dégivrage en cours (mot 3, bit 15) : métrique booléenne 16. */
export function defrostId(prefix: string, slot: number): string {
  return entityFor(prefix, 'binary_sensor', 'data_' + (176 + slot * 32 + 16));
}
export function defrostStatus(states: EntityStates, prefix: string, slot: number): string {
  return yesNo(states[defrostId(prefix, slot)]?.state);
}
function yesNo(state: string | undefined): string {
  return state === 'on' ? 'Oui' : state === 'off' ? 'Non' : 'Indisponible';
}
export const normalizeSerialDeviceConfig = withDesign(normalizeSerialDeviceConfigBase);
