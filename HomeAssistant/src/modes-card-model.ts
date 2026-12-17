import { withDesign } from './design';
import { normalizeController } from './entities';

export const ORDER = ['Auto', 'Manu', 'Hiver'];

export interface ModesConfig {
  type: string;
  title: string;
  instance: string;
  controller?: string;
  grid_options?: Record<string, unknown>;
}

function normalizeModesConfigBase(input: unknown): ModesConfig {
  if (!input || typeof input !== 'object' || Array.isArray(input)) throw new Error('Configuration objet attendue');
  const raw = input as Record<string, unknown>;
  const title = raw.title ?? 'Mode de fonctionnement';
  if (typeof title !== 'string' || !title.trim()) throw new Error('Titre invalide');
  const grid_options = raw.grid_options;
  if (grid_options !== undefined && (!grid_options || typeof grid_options !== 'object' || Array.isArray(grid_options))) {
    throw new Error('grid_options doit être un objet');
  }
  return {
    type: 'custom:flowio-modes-card', title, instance: '', controller: normalizeController(raw.controller),
    ...(grid_options ? { grid_options: grid_options as Record<string, unknown> } : {})
  };
}
export const normalizeModesConfig = withDesign(normalizeModesConfigBase);

/** Modes proposés : uniquement Auto, Manuel, Hiver (si publiés par le firmware), dans cet ordre. */
export function modeChoices(options: unknown): string[] {
  const supplied = Array.isArray(options) ? options.filter((value): value is string => typeof value === 'string') : [];
  return ORDER.filter(mode => supplied.includes(mode));
}

