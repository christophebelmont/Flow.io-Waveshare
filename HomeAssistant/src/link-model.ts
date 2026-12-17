import { withDesign } from './design';
import { normalizeController } from './entities';

export interface LinkConfig {
  type: string;
  instance: string;
  controller?: string;
}

function normalizeLinkConfigBase(input: unknown): LinkConfig {
  if (!input || typeof input !== 'object' || Array.isArray(input)) throw new Error('Configuration objet attendue');
  const raw = input as Record<string, unknown>;
  return { type: 'custom:flowio-link-card', instance: '', controller: normalizeController(raw.controller) };
}
export const normalizeLinkConfig = withDesign(normalizeLinkConfigBase);

/** Adresse http:// de l'interface web du contrôleur, d'après son IP (IPv4 uniquement, sinon aucune). */
export function webAddress(ip: unknown): string | undefined {
  if (typeof ip !== 'string') return undefined;
  const value = ip.trim();
  const match = /^(\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3})$/.exec(value);
  return match && match.slice(1).every(part => Number(part) <= 255) ? `http://${value}` : undefined;
}
