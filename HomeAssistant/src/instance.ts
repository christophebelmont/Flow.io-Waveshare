import type { ReactiveController, ReactiveControllerHost } from 'lit';
import { DEFINITIONS } from './entities';
import { setRegistryEntities, uniqueIdHasSuffix, type RegistryEntity } from './instance-registry';

/** Une instance Flow.io détectée dans le registre Home Assistant (`instance` = id de l'appareil). */
export interface FlowioInstance { deviceId: string; name: string; instance: string }

interface RegistryDevice { id: string; name?: string | null; name_by_user?: string | null }
type CallWS = <T>(message: Record<string, unknown>) => Promise<T>;

const MIN_SIGNATURES = 3;
const CACHE_MS = 30_000;
const SIGNATURES = Object.values(DEFINITIONS).map(([domain, suffix]) => ({ domain: domain as string, suffix: suffix as string }));

/**
 * Détecte les instances Flow.io : appareil MQTT dont au moins 3 rôles firmware sont présents, retrouvés par
 * l'unique_id (fabricant, modèle et préfixe sont configurables : ce ne sont pas des filtres).
 */
export function detectInstances(devices: readonly RegistryDevice[], entities: readonly RegistryEntity[]): FlowioInstance[] {
  const found: FlowioInstance[] = [];
  for (const device of devices) {
    const owned = entities.filter(entity => entity.device_id === device.id && entity.unique_id && !entity.disabled_by &&
      (!entity.platform || entity.platform === 'mqtt'));
    const roles = SIGNATURES.filter(({ domain, suffix }) =>
      owned.some(entity => entity.entity_id.startsWith(domain + '.') && uniqueIdHasSuffix(entity.unique_id!, suffix)));
    if (roles.length >= MIN_SIGNATURES) {
      found.push({ deviceId: device.id, name: device.name_by_user || device.name || device.id, instance: device.id });
    }
  }
  return found.sort((a, b) => a.name.localeCompare(b.name));
}

const cache = new WeakMap<CallWS, { at: number; list?: FlowioInstance[]; pending?: Promise<FlowioInstance[]> }>();

export function loadInstances(callWS: CallWS): Promise<FlowioInstance[]> {
  const entry = cache.get(callWS) ?? {} as { at: number; list?: FlowioInstance[]; pending?: Promise<FlowioInstance[]> };
  cache.set(callWS, entry as never);
  if (entry.pending) return entry.pending;
  entry.pending = Promise.all([
    callWS<RegistryDevice[]>({ type: 'config/device_registry/list' }),
    callWS<RegistryEntity[]>({ type: 'config/entity_registry/list' })
  ]).then(([devices, entities]) => {
    setRegistryEntities(entities);
    entry.list = detectInstances(devices, entities);
    entry.at = Date.now();
    return entry.list;
  }).finally(() => { entry.pending = undefined; });
  return entry.pending;
}

export function cachedInstances(callWS: CallWS): FlowioInstance[] | undefined {
  const entry = cache.get(callWS);
  if (entry?.list && Date.now() - entry.at < CACHE_MS) return entry.list;
  return undefined;
}

/** Choix de l'instance : appareil demandé, sinon l'unique instance détectée, sinon aucune (jamais de repli silencieux). */
export function selectInstance(list: readonly FlowioInstance[], controller?: string): FlowioInstance | undefined {
  if (controller) return list.find(item => item.deviceId === controller);
  return list.length === 1 ? list[0] : undefined;
}

interface InstanceConfig { instance: string; controller?: string }
interface WithWS { callWS?: CallWS; states?: unknown }

/** Renseigne `config.instance` avant chaque rendu à partir du registre HA. */
export class InstanceController implements ReactiveController {
  constructor(
    private readonly host: ReactiveControllerHost,
    private readonly hass: () => WithWS | undefined,
    private readonly config: () => InstanceConfig | undefined
  ) { host.addController(this); }

  hostUpdate(): void {
    const callWS = this.hass()?.callWS, config = this.config();
    if (!callWS || !config) return;
    const list = cachedInstances(callWS);
    if (list) { if (list.length) config.instance = selectInstance(list, config.controller)?.instance ?? ''; return; }
    void loadInstances(callWS).then(() => this.host.requestUpdate()).catch(() => undefined);
  }
}

/** Champ « instance » des éditeurs : liste des instances Flow.io détectées, sinon sélecteur d'appareil générique. */
export function controllerField(list?: readonly FlowioInstance[]) {
  return {
    name: 'controller',
    selector: list?.length
      ? { select: { mode: 'dropdown', options: list.map(item => ({ value: item.deviceId, label: item.name })) } }
      : { device: { integration: 'mqtt' } }
  };
}

interface EditorHost extends ReactiveControllerHost { dispatchEvent(event: Event): boolean }

/**
 * Éditeur : charge les instances détectées et, s'il y en a plusieurs et qu'aucune n'est choisie,
 * pré-sélectionne la première (visible dans le YAML, modifiable ensuite).
 */
export class EditorInstances implements ReactiveController {
  list?: FlowioInstance[];
  private preselected = false;
  constructor(
    private readonly host: EditorHost,
    private readonly hass: () => WithWS | undefined,
    private readonly config: () => { controller?: string } | undefined
  ) { host.addController(this); }

  hostUpdate(): void {
    const callWS = this.hass()?.callWS, config = this.config();
    if (!callWS || !config) return;
    const cached = cachedInstances(callWS);
    if (!cached) {
      void loadInstances(callWS).then(() => this.host.requestUpdate()).catch(() => undefined);
      return;
    }
    this.list = cached;
    if (this.preselected || config.controller || cached.length < 2) return;
    this.preselected = true;
    const { instance: _instance, ...rest } = config as Record<string, unknown>;
    this.host.dispatchEvent(new CustomEvent('config-changed', {
      detail: { config: { ...rest, controller: cached[0].deviceId } }, bubbles: true, composed: true
    }));
  }
}
