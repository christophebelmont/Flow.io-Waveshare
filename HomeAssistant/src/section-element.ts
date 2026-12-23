import { LitElement, html, css, nothing, type TemplateResult } from 'lit';

/**
 * Les anciennes cartes Flow.io ne sont plus proposées seules : elles ne s'affichent que comme sections de la carte
 * unique `flowio-card`. `flowio-card` marque chaque composant qu'elle instancie ; sans cette marque, une carte est
 * utilisée directement dans un tableau de bord et affiche l'avis d'obsolescence à la place de son contenu.
 */

/** Attribut posé par la carte unique sur chaque composant qu'elle instancie (jamais par l'utilisateur). */
export const SECTION_ATTRIBUTE = 'data-flowio-section';

/** Marque un composant comme instancié par la carte unique. */
export function markSectionElement(element: HTMLElement): void {
  element.setAttribute(SECTION_ATTRIBUTE, '');
}

/** Vrai quand le composant est utilisé comme section de la carte unique, et non comme carte autonome. */
export function isSectionElement(element: HTMLElement): boolean {
  return element.hasAttribute(SECTION_ATTRIBUTE);
}

/** Avis affiché à la place d'une ancienne carte encore utilisée seule dans un tableau de bord. */
class FlowioObsoleteNotice extends LitElement {
  render() {
    return html`<ha-card><div class=notice role=status>
      <ha-icon icon=mdi:card-remove-outline aria-hidden=true></ha-icon>
      <div>
        <strong>Cette carte n’est plus proposée seule.</strong>
        <p>Ajouter une carte unique Flow.io (<code>type: custom:flowio-card</code>) puis y placer cette carte comme section.</p>
      </div>
    </div></ha-card>`;
  }

  static styles = css`
    :host{display:block;color:var(--primary-text-color);font-family:var(--ha-font-family-body,inherit)}
    .notice{display:flex;align-items:flex-start;gap:12px;padding:16px}
    ha-icon{flex:0 0 auto;color:var(--warning-color,#b45309);--mdc-icon-size:24px}
    strong{display:block;font-weight:650;font-size:calc(1rem * var(--flowio-font-scale, 1.32));line-height:1.3}
    p{margin:6px 0 0;color:var(--secondary-text-color);font-size:calc(.82rem * var(--flowio-font-scale, 1.32));line-height:1.45}
    code{font-family:var(--code-font-family,monospace);background:var(--secondary-background-color);border-radius:5px;padding:1px 5px}
  `;
}
if (!customElements.get('flowio-obsolete-notice')) customElements.define('flowio-obsolete-notice', FlowioObsoleteNotice);

/**
 * Base des cartes Flow.io devenues des sections de la carte unique. Le contenu est rendu par `renderSection` ;
 * hors de la carte unique, la carte affiche l'avis d'obsolescence.
 */
export abstract class FlowioSectionElement extends LitElement {
  render(): TemplateResult | typeof nothing {
    return isSectionElement(this) ? this.renderSection() : html`<flowio-obsolete-notice></flowio-obsolete-notice>`;
  }

  /** Contenu de la carte, rendu uniquement lorsqu'elle est utilisée comme section de la carte unique. */
  protected abstract renderSection(): TemplateResult | typeof nothing;
}
