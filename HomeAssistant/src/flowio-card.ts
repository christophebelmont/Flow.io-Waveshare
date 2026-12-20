import { LitElement, html, css, nothing } from 'lit';
import './flowio-cards';
import { applyDesignStyles } from './design';
import './flowio-element';
import { normalizeUnifiedConfig, serializeUnifiedConfig, childConfig, elementConfig, isElement, sectionIcon, sectionLabel, type UnifiedConfig, type UnifiedSection, SECTIONS } from './unified-model';
import { markSectionElement } from './section-element';
import type { Hass } from './model';

type CardElement = HTMLElement & { hass?: Hass; setConfig?: (config: unknown) => void };

/**
 * Carte unique Flow.io : affiche, dans l'ordre choisi, des sections qui réutilisent les cartes Flow.io existantes
 * (mêmes visuels, mêmes options), séparées au besoin par des lignes de séparation.
 */
export class FlowioCard extends LitElement {
  static properties = { hass: { attribute: false }, config: { state: true }, error: { state: true } };
  declare hass?: Hass;
  declare config?: UnifiedConfig;
  declare error?: string;
  private readonly mounted = new Map<number, { element: CardElement; key: string }>();

  static getConfigElement() { return document.createElement('flowio-card-editor'); }
  /** Carte neuve : titre « Flow.io » (effaçable dans l'éditeur) et logo seul. */
  static getStubConfig() { return { ...serializeUnifiedConfig(normalizeUnifiedConfig({})), title: 'Flow.io' }; }
  getCardSize() { return Math.max(1, this.config?.sections.filter(s => s.enabled).length ?? 1) * 3; }
  getGridOptions() { return { columns: 12, min_columns: 6 }; }

  setConfig(input: unknown) {
    try { this.config = normalizeUnifiedConfig(input); this.error = undefined; }
    catch (error) { this.error = error instanceof Error ? error.message : 'Configuration invalide'; throw error; }
  }

  connectedCallback() { super.connectedCallback(); applyDesignStyles(this.renderRoot); }

  private heading(section: UnifiedSection) {
    return section.title ? html`<div class=heading><ha-icon .icon=${sectionIcon(section)} aria-hidden=true></ha-icon><span>${section.title}</span></div>` : nothing;
  }

  render() {
    const config = this.config;
    if (!config) return html`<ha-card><div class=message>${this.error ?? 'En attente de configuration…'}</div></ha-card>`;
    const columns = config.columns ? `repeat(${config.columns},minmax(0,1fr))` : 'repeat(auto-fit,minmax(min(100%,360px),1fr))';
    return html`<div class=root>
      ${config.title ? html`<h2 class=title>${config.title}</h2>` : nothing}
      <div class=grid style=${`grid-template-columns:${columns}`}>
        ${config.sections.map((section, index) => !section.enabled ? nothing : section.type === 'separator'
          ? html`<div class=separator data-style=${section.style} role=separator>${section.style === 'space' ? nothing : html`<span class=line></span>`}${section.title || section.icon ? html`<span class=label><ha-icon .icon=${sectionIcon(section)} aria-hidden=true></ha-icon>${section.title ?? ''}</span><span class=line></span>` : nothing}</div>`
          : isElement(section) ? html`<div class=element data-element=${section.type}><div class=slot data-index=${index}></div></div>`
          : html`<section class=section data-section=${section.type}>${this.heading(section)}<div class=slot data-index=${index}></div></section>`)}
      </div>
    </div>`;
  }

  protected updated() {
    const config = this.config;
    if (!config) return;
    for (const slot of Array.from(this.renderRoot.querySelectorAll<HTMLElement>('.slot'))) {
      const index = Number(slot.dataset.index), section = config.sections[index];
      if (!section || section.type === 'separator') continue;
      const tag = isElement(section) ? 'flowio-element' : SECTIONS[section.type].tag, child = isElement(section) ? elementConfig(config, section) : childConfig(config, section), key = tag + JSON.stringify(child);
      let entry = this.mounted.get(index);
      if (!entry || entry.element.localName !== tag || entry.element.parentElement !== slot) {
        slot.replaceChildren();
        entry = { element: document.createElement(tag) as CardElement, key: '' };
        markSectionElement(entry.element);
        slot.append(entry.element);
        this.mounted.set(index, entry);
      }
      if (entry.key !== key) {
        try { entry.element.setConfig?.(child); entry.key = key; }
        catch (error) { slot.replaceChildren(Object.assign(document.createElement('p'), { className: 'section-error', textContent: `${sectionLabel(section)} : ${error instanceof Error ? error.message : 'configuration invalide'}` })); this.mounted.delete(index); continue; }
      }
      if (this.hass && entry.element.hass !== this.hass) entry.element.hass = this.hass;
    }
  }

  static styles = css`
    :host{display:block;container-type:inline-size;color:var(--primary-text-color);font-family:var(--ha-font-family-body,inherit)}
    .title{margin:0 0 12px;padding:0 4px;font-size:calc(1.15rem * var(--flowio-font-scale, 1.32));font-weight:600}
    .grid{display:grid;gap:12px;align-items:start}
    .section,.element{min-width:0}
    .heading{display:flex;align-items:center;gap:8px;margin:0 0 8px;padding:0 4px;font-weight:600;font-size:calc(.95rem * var(--flowio-font-scale, 1.32))}
    .heading ha-icon{--mdc-icon-size:20px;color:var(--primary-color)}
    .separator{grid-column:1/-1;display:flex;align-items:center;gap:10px;margin:4px 0;color:var(--secondary-text-color)}
    .separator .line{flex:1;border-top:1px solid var(--divider-color)}
    .separator[data-style=dashed] .line{border-top-style:dashed}
    .separator[data-style=space]{min-height:12px}
    .separator .label{display:inline-flex;align-items:center;gap:6px;font-size:calc(.8rem * var(--flowio-font-scale, 1.32));font-weight:600}
    .separator .label ha-icon{--mdc-icon-size:18px}
    .message,.section-error{padding:16px;color:var(--error-color)}
  `;
}

if (!customElements.get('flowio-card')) customElements.define('flowio-card', FlowioCard);
const registry = window as Window & { customCards?: Array<Record<string, unknown>> };
registry.customCards ??= [];
if (!registry.customCards.some(card => card.type === 'flowio-card')) {
  registry.customCards.push({ type: 'flowio-card', name: 'Flow.io', description: 'Carte unique Flow.io : sections au choix (jauges, modes, équipements, alarmes, historiques…).', preview: true });
}
