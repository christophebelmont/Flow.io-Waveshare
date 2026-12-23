import { withDesign } from './design';
import { normalizeController } from './entities';

export interface FiltrationConfig {
  type: string;
  title: string;
  description: string;
  instance: string;
  controller?: string;
  /** Affiche la pompe animée dans l'en-tête de la carte. */
  show_pump: boolean;
  grid_options?: Record<string, unknown>;
}

export const FILTRATION_DESCRIPTION = 'La plage de filtration combine contraintes horaires et température d’eau pour protéger le bassin.';

function normalizeFiltrationConfigBase(input: unknown): FiltrationConfig {
  if (!input || typeof input !== 'object' || Array.isArray(input)) {
    throw new Error('Configuration objet attendue');
  }
  const raw = input as Record<string, unknown>;
  const title = raw.title ?? 'Filtration';
  if (typeof title !== 'string' || !title.trim()) throw new Error('Titre invalide');
  const description = raw.description ?? FILTRATION_DESCRIPTION;
  if (typeof description !== 'string') throw new Error('Description invalide');
  const show_pump = raw.show_pump === undefined ? true : raw.show_pump;
  if (typeof show_pump !== 'boolean') throw new Error('show_pump doit être vrai ou faux');
  const grid_options = raw.grid_options === undefined ? undefined : raw.grid_options;
  if (grid_options !== undefined && (!grid_options || typeof grid_options !== 'object' || Array.isArray(grid_options))) {
    throw new Error('grid_options doit être un objet');
  }
  return {
    type: 'custom:flowio-filtration-card',
    title,
    description,
    instance: '', controller: normalizeController(raw.controller),
    show_pump,
    ...(grid_options ? { grid_options: grid_options as Record<string, unknown> } : {})
  };
}
export const normalizeFiltrationConfig = withDesign(normalizeFiltrationConfigBase);
