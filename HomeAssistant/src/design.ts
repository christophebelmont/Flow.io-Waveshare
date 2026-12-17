/** Design visuel commun à toutes les cartes : `standard` (thème HA) ou `flowio` (fond bleu d'origine). */
export type Design = 'standard' | 'flowio';

export function normalizeDesign(value: unknown): Design {
  if (value === undefined) return 'standard';
  if (value !== 'standard' && value !== 'flowio') throw new Error('Design attendu : standard ou flowio');
  return value;
}

/** `entity_prefix` (ancienne configuration) n'est plus géré : refus explicite plutôt que valeur ignorée. */
export function rejectLegacyPrefix(input: unknown): void {
  if (input && typeof input === 'object' && 'entity_prefix' in input) {
    throw new Error('entity_prefix n’existe plus : choisir l’instance Flow.io (controller) dans l’éditeur de la carte');
  }
}

/** Ajoute `design` au résultat d'un normaliseur de configuration (un seul endroit pour toutes les cartes). */
export function withDesign<A extends unknown[], T extends object>(fn: (input: unknown, ...rest: A) => T) {
  return (input: unknown, ...rest: A): T & { design: Design } => (rejectLegacyPrefix(input), {
    ...fn(input, ...rest),
    design: normalizeDesign((input as { design?: unknown } | null | undefined)?.design)
  });
}

/** Classe CSS à poser sur `<ha-card>`. */
export function designClass(config?: unknown): string {
  return (config as { design?: unknown } | undefined)?.design === 'flowio' ? 'flowio' : '';
}

export const designField = {
  name: 'design',
  selector: { select: { mode: 'dropdown', options: [{ value: 'standard', label: 'Standard' }, { value: 'flowio', label: 'Flow.io' }] } }
};

/** Feuille commune : design Flow.io (variables de thème redéfinies : textes clairs sur fond bleu) et message d'instance manquante. */
const DESIGN_CSS = `
ha-card.flowio{background:linear-gradient(120deg,#0b3f6b,#0a3055 55%,#082a49);border:0;color:#fff;
--primary-text-color:#fff;--secondary-text-color:rgba(255,255,255,.78);--divider-color:rgba(255,255,255,.18);
--card-background-color:#0a3055;--ha-card-background:#0a3055;--secondary-background-color:rgba(255,255,255,.08);
--primary-color:#5fd0e0;--flowio-surface:rgba(255,255,255,.07);--flowio-panel:rgba(255,255,255,.07)}

:host([data-instance])::before{display:block;padding:8px 16px;font-size:.85rem;color:var(--warning-color,#b45309)}
:host([data-instance=choose])::before{content:"Choisir l’instance Flow.io dans la configuration de la carte (plusieurs instances détectées)."}
:host([data-instance=none])::before{content:"Aucune instance Flow.io détectée (la détection demande un compte administrateur Home Assistant)."}
`;
let sheet: CSSStyleSheet | undefined;

/** Ajoute la feuille de style du design dans le shadow root d'une carte (une fois, sans toucher aux styles de chaque carte). */
export function applyDesignStyles(root: Node | undefined | null): void {
  const target = root as (ShadowRoot & { adoptedStyleSheets?: CSSStyleSheet[] }) | undefined | null;
  if (!target?.adoptedStyleSheets || typeof CSSStyleSheet === 'undefined') return;
  try {
    sheet ??= (() => { const s = new CSSStyleSheet(); s.replaceSync(DESIGN_CSS); return s; })();
    if (!target.adoptedStyleSheets.includes(sheet)) target.adoptedStyleSheets = [...target.adoptedStyleSheets, sheet];
  } catch { /* navigateur sans feuilles adoptées : design standard */ }
}
