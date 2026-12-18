/** Modèle du bloc « État du bassin » : mêmes états et mêmes phrases que le bandeau d'accueil de l'interface web. */
import { alarmEntries } from './alarms-model';
import { withDesign } from './design';
import { normalizeController } from './entities';
import { entityFor } from './instance-registry';
import { available, type Hass } from './model';
import { commonEntityPrefix, displayName } from './names';
import { modeId, treatmentFromFirmware, type Treatment } from './modes-model';
import { formatHour } from './timing-model';

export interface PoolStatusConfig {
  type: string;
  instance: string;
  controller?: string;
}

export type StatusTone = 'ok' | 'alert' | 'unknown';

export interface PoolStatus {
  tone: StatusTone;
  label: string;
}

const TREATMENT_LABELS: Record<Treatment, string> = {
  disabled: 'Désactivé',
  chlorine_bromine: 'Chlore / Brome',
  electrolyzer: 'Électrolyse',
  oxygen: 'Oxygène actif'
};
const UNKNOWN = 'Inconnu', UNKNOWN_HOUR = '--:--';

function normalizePoolStatusConfigBase(input: unknown): PoolStatusConfig {
  if (!input || typeof input !== 'object' || Array.isArray(input)) throw new Error('Configuration objet attendue');
  const raw = input as Record<string, unknown>;
  return { type: 'custom:flowio-pool-status-card', instance: '', controller: normalizeController(raw.controller) };
}
export const normalizePoolStatusConfig = withDesign(normalizePoolStatusConfigBase);

/** État général : première alarme active, sinon état normal si la surveillance est disponible. */
export function poolStatus(hass: Hass | undefined, instance: string): PoolStatus {
  const alarms = alarmEntries(hass, instance), alarm = alarms.find(entry => entry.active);
  if (alarm) {
    // Même règle que la carte Alarmes : le préfixe commun (nom de l'appareil) n'est pas répété.
    const prefix = commonEntityPrefix(alarms.map(entry => entry.entityId), hass?.states);
    return { tone: 'alert', label: `Alarme - ${displayName(alarm.title, prefix)}` };
  }
  const count = hass?.states[entityFor(instance, 'sensor', 'alm_active_count')];
  const global = hass?.states[entityFor(instance, 'binary_sensor', 'alm_any_active')];
  if ((available(count) && Number(count.state) > 0) || global?.state === 'on') return { tone: 'alert', label: 'Alarme en cours' };
  if (available(count) && Number(count.state) === 0) return { tone: 'ok', label: 'État normal' };
  return { tone: 'unknown', label: 'État indisponible' };
}

/** Phrase du mode de fonctionnement (`select.<instance>_pl_operating_mode`) ; vide si le mode n'est pas disponible. */
export function statusDescription(hass: Hass | undefined, instance: string): string {
  const hour = (suffix: string) => formatHour(hass?.states[entityFor(instance, 'sensor', suffix)]?.state) ?? UNKNOWN_HOUR;
  const filtration = () => `filtration ${hour('pl_flt_start')}-${hour('pl_flt_stop')}`;
  switch (hass?.states[entityFor(instance, 'select', 'pl_operating_mode')]?.state) {
    case 'Manu':
      return 'Manu : commandes manuelles, sans filtration ni régulation automatiques. Les protections restent actives.';
    case 'Hiver':
      return `Hiver : ${filtration()} et antigel. Dosages, chauffage, robot et remplissage automatiques suspendus.`;
    case 'Auto': {
      const treatment = treatmentFromFirmware(hass, instance);
      const heater = hass?.states[modeId(instance, 'heater_auto')];
      const heaterLabel = available(heater) ? (heater.state === 'on' ? 'auto' : 'arrêt') : UNKNOWN.toLowerCase();
      return `Mode automatique : ${filtration()}, traitement ${treatment ? TREATMENT_LABELS[treatment] : UNKNOWN}, chauffage ${heaterLabel}.`;
    }
    default:
      return '';
  }
}
