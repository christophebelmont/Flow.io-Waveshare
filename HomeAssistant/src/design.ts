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
/** Vague du design Flow.io : un seul motif, partagé par toutes les cartes (modifier ici change partout). */
const WAVE = "url(\"data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 1200 90' preserveAspectRatio='none'%3E%3Cpath fill='rgba(255,255,255,.07)' d='M0,55 C150,90 350,10 600,45 C850,80 1050,20 1200,50 L1200,90 L0,90 Z'/%3E%3Cpath fill='rgba(255,255,255,.10)' d='M0,70 C200,40 400,95 600,65 C800,35 1000,85 1200,60 L1200,90 L0,90 Z'/%3E%3C/svg%3E\")";
const DESIGN_CSS = `
ha-card.flowio{background:linear-gradient(120deg,#0b3f6b,#0a3055 55%,#082a49);border:0;color:#fff;
--primary-text-color:#fff;--secondary-text-color:rgba(255,255,255,.78);--divider-color:rgba(255,255,255,.18);
--card-background-color:#0a3055;--ha-card-background:#0a3055;--secondary-background-color:rgba(255,255,255,.08);
--primary-color:#5fd0e0;--flowio-surface:rgba(255,255,255,.07);--flowio-panel:rgba(255,255,255,.07)}

ha-card.flowio{position:relative;overflow:hidden}
ha-card.flowio::after{content:'';position:absolute;inset:auto 0 0 0;height:64px;pointer-events:none;background:${WAVE} bottom/100% 100% no-repeat}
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
