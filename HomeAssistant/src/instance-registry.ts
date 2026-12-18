/**
 * Résolution des entités d'une instance Flow.io.
 *
 * Une instance détectée dans le registre HA est identifiée par l'id de son appareil. Ses entités sont
 * retrouvées par l'`unique_id` du firmware (deviceId_objectId[_nom]), jamais par la forme de l'entity_id,
 * que l'utilisateur ou HA peut changer. Absente, désactivée ou ambiguë : chaîne vide (aucun repli).
 * Une instance non enregistrée (tests, démo sans registre) garde la construction `domaine.préfixe_suffixe`.
 */
export interface RegistryEntity {
  entity_id: string;
  device_id?: string | null;
  unique_id?: string | null;
  platform?: string;
  disabled_by?: string | null;
}

const byDevice = new Map<string, RegistryEntity[]>();

export function setRegistryEntities(entities: readonly RegistryEntity[]): void {
  byDevice.clear();
  for (const entity of entities) {
    if (!entity.device_id || !entity.unique_id || entity.disabled_by) continue;
    if (entity.platform && entity.platform !== 'mqtt') continue;
    (byDevice.get(entity.device_id) ?? byDevice.set(entity.device_id, []).get(entity.device_id)!).push(entity);
  }
}

const versions = new Map<string, string>();
export function setDeviceVersions(devices: readonly { id: string; sw_version?: string | null }[]): void {
  versions.clear();
  for (const device of devices) if (device.sw_version) versions.set(device.id, device.sw_version);
}
/** Version du logiciel Flow.io de l'instance (sw_version de l'appareil), undefined si inconnue. */
export function softwareVersion(instance: string): string | undefined { return versions.get(instance); }

/** Entités enregistrées (MQTT, activées) d'une instance : vide si l'instance est inconnue. */
export function instanceEntities(instance: string): readonly RegistryEntity[] { return byDevice.get(instance) ?? []; }

export function isRegisteredInstance(instance: string): boolean {
  return byDevice.has(instance);
}

/** Identité firmware = deviceId_objectId[_nom] : le suffixe métier est délimité par des underscores. */
export function uniqueIdHasSuffix(uniqueId: string, suffix: string): boolean {
  return !!suffix && ('_' + uniqueId + '_').includes('_' + suffix + '_');
}

function bySuffix(entities: readonly RegistryEntity[], domain: string, suffix: string): RegistryEntity | undefined {
  const inDomain = entities.filter(entity => entity.entity_id.startsWith(domain + '.'));
  // Une identité qui se termine par le suffixe est prioritaire (io_ph ≠ io_ph_pmp).
  const exact = inDomain.filter(entity => entity.unique_id!.endsWith('_' + suffix));
  if (exact.length) return exact.length === 1 ? exact[0] : undefined;
  const partial = inDomain.filter(entity => uniqueIdHasSuffix(entity.unique_id!, suffix));
  return partial.length === 1 ? partial[0] : undefined;
}

/** entity_id d'une entité à suffixe firmware fixe ('' si absente, désactivée ou ambiguë). */
export function entityFor(instance: string, domain: string, suffix: string): string {
  const entities = byDevice.get(instance);
  if (entities) return bySuffix(entities, domain, suffix)?.entity_id ?? '';
  return `${domain}.${instance ? instance + '_' : ''}${suffix}`;
}

export interface InstanceEntry { entityId: string; key: string }

/**
 * Entités d'une instance dans les domaines donnés. `key` est l'unique_id (instance enregistrée) ou
 * l'entity_id (instance non enregistrée) : on y cherche les motifs firmware (alm_<n>_active, etc.).
 */
export function instanceEntries(
  instance: string, states: Record<string, unknown>, domains: readonly string[]
): InstanceEntry[] {
  const entities = byDevice.get(instance);
  if (entities) {
    return entities
      .filter(entity => domains.some(domain => entity.entity_id.startsWith(domain + '.')) && entity.entity_id in states)
      .map(entity => ({ entityId: entity.entity_id, key: entity.unique_id! }));
  }
  if (!instance) return []; // instance non résolue : jamais toutes les entités de Home Assistant
  const stems = domains.map(domain => `${domain}.${instance}_`);
  return Object.keys(states)
    .filter(id => stems.some(stem => id.startsWith(stem)))
    .map(id => ({ entityId: id, key: id }));
}

export function instanceEntityIds(instance: string, states: Record<string, unknown>, domains: readonly string[]): string[] {
  return instanceEntries(instance, states, domains).map(entry => entry.entityId).sort();
}

/** unique_id d'une entité d'instance enregistrée, sinon l'entity_id lui-même (motifs firmware : alm_<n>_active…). */
export function entityKey(entityId: string): string {
  for (const entities of byDevice.values()) {
    const found = entities.find(entity => entity.entity_id === entityId);
    if (found) return found.unique_id!;
  }
  return entityId;
}
