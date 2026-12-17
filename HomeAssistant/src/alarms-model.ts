import { withDesign } from './design';
import { entityFor, instanceEntries } from './instance-registry';
import { normalizeController } from './entities';
import { available, type Hass } from './model';

export interface AlarmsConfig {
  type: string;
  title: string;
  instance: string;
  controller?: string;
  name_prefix: string;
  grid_options?: Record<string, unknown>;
}

export interface AlarmEntry {
  id: string;
  entityId: string;
  title: string;
  resetEntity: string;
  active: boolean;
}

export interface AlarmSummary {
  total: number;
  active: number;
  tone: 'ok' | 'alert' | 'unknown';
  label: string;
}

function normalizeAlarmsConfigBase(input: unknown): AlarmsConfig {
  if (!input || typeof input !== 'object' || Array.isArray(input)) throw new Error('Configuration objet attendue');
  const raw = input as Record<string, unknown>;
  const title = raw.title ?? 'Alarmes';
  if (typeof title !== 'string' || !title.trim()) throw new Error('Titre invalide');
  const name_prefix = raw.name_prefix ?? '';
  if (typeof name_prefix !== 'string') throw new Error('name_prefix doit être un texte');
  const grid_options = raw.grid_options === undefined ? undefined : raw.grid_options;
  if (grid_options !== undefined && (!grid_options || typeof grid_options !== 'object' || Array.isArray(grid_options))) {
    throw new Error('grid_options doit être un objet');
  }
  return {
    type: 'custom:flowio-alarms-card',
    title,
    instance: '', controller: normalizeController(raw.controller),
    name_prefix,
    ...(grid_options ? { grid_options: grid_options as Record<string, unknown> } : {})
  };
}

export function alarmEntries(hass: Hass | undefined, prefix: string): AlarmEntry[] {
  const found = instanceEntries(prefix, hass?.states ?? {}, ['binary_sensor']).flatMap(({ entityId, key }) => {
    const match = /(?:^|[._])alm_([0-9]+)_active(?:_|$)/.exec(key);
    const state = hass?.states[entityId];
    if (!match || !state) return [];
    const id = match[1];
    const title = typeof state.attributes.friendly_name === 'string' ? state.attributes.friendly_name : `Alarme #${id}`;
    return [{ id, entityId, title, resetEntity: entityFor(prefix, 'button', `alm_${id}_reset`), active: state.state === 'on' }];
  });
  // Une alarme peut exister sous deux identités (ancienne et nouvelle) : on garde l'entité disponible, une seule par alarme.
  const byId = new Map<string, AlarmEntry>();
  for (const entry of found) {
    const kept = byId.get(entry.id);
    if (!kept || (!available(hass?.states[kept.entityId]) && available(hass?.states[entry.entityId]))) byId.set(entry.id, entry);
  }
  return [...byId.values()].sort((a, b) => Number(a.id) - Number(b.id));
}

export function alarmSummary(hass: Hass | undefined, prefix: string): AlarmSummary {
  const entries = alarmEntries(hass, prefix);
  const active = entries.filter(entry => entry.active).length;
  const countState = hass?.states[entityFor(prefix, 'sensor', 'alm_active_count')];
  if (!entries.length && !countState) return { total: 0, active: 0, tone: 'unknown', label: 'Surveillance indisponible' };
  const total = entries.length || (available(countState) ? Number(countState.state) || 0 : 0);
  if (active > 0) return { total, active, tone: 'alert', label: `${active} alarme${active > 1 ? 's' : ''} active${active > 1 ? 's' : ''}` };
  return { total, active: 0, tone: 'ok', label: 'Tout est normal' };
}
export const normalizeAlarmsConfig = withDesign(normalizeAlarmsConfigBase);
