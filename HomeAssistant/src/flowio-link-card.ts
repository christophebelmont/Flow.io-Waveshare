import { LitElement, html, css, nothing } from 'lit';
import { designClass, designField } from './design';
import { EditorInstances, InstanceController, controllerField } from './instance';
import { entityFor } from './instance-registry';
import { LOGO_FLOWIO } from './logo-art';
import { normalizeLinkConfig, webAddress, type LinkConfig } from './link-model';
import type { Hass } from './model';

/** Lien vers l'interface web du contrôleur : ouvre l'adresse IP (capteur firmware `wifi_ip`) dans un nouvel onglet. */
class FlowioLinkCard extends LitElement {
  readonly instanceResolver = new InstanceController(this, () => this.hass, () => this.config);
  static properties = { hass: { attribute: false }, config: { state: true } };
  declare hass?: Hass;
  private config?: LinkConfig;

  static getConfigElement() { return document.createElement('flowio-link-card-editor'); }
  static getStubConfig() { return normalizeLinkConfig({}); }
  setConfig(input: unknown) { this.config = normalizeLinkConfig(input); }
  getCardSize() { return 1; }

  render() {
    const config = this.config, hass = this.hass;
    if (!config || !hass) return html`<ha-card><div class=body>En attente de Home Assistant…</div></ha-card>`;
    const state = hass.states[entityFor(config.instance, 'sensor', 'wifi_ip')];
    const url = state && !['unknown', 'unavailable', ''].includes(state.state) ? webAddress(state.state) : undefined;
    return html`<ha-card class=${designClass(this.config)}><div class=body>
      ${url
        ? html`<a class=link href=${url} target=_blank rel="noopener noreferrer"><span class=logo><img src=${LOGO_FLOWIO} alt="Flow.io"></span><span class=address>${url}</span><ha-icon icon="mdi:open-in-new" aria-hidden=true></ha-icon></a>`
        : html`<div class=link data-empty=true><span class=logo><img src=${LOGO_FLOWIO} alt="Flow.io"></span><span class=address>Adresse IP indisponible</span></div>`}
    </div></ha-card>`;
  }

  static styles = css`
    :host{display:block;container-type:inline-size;color:var(--primary-text-color);font-family:var(--ha-font-family-body,inherit)}
    ha-card{overflow:hidden}
    .body{padding:12px 16px}
    .link{display:flex;align-items:center;gap:14px;color:inherit;text-decoration:none}
    a.link:hover .address{text-decoration:underline}
    .logo{display:flex;flex-shrink:0;padding:6px 12px;border-radius:12px;background:#fff}
    .logo img{display:block;height:28px;width:auto}
    .address{flex:1;min-width:0;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;font-weight:600;font-size:calc(.95rem * var(--flowio-font-scale, 1.32))}
    .link[data-empty=true]{opacity:.7}
    .link ha-icon{--mdc-icon-size:20px;color:var(--secondary-text-color)}
    ha-card.flowio .link ha-icon{color:rgba(255,255,255,.8)}
  `;
}

class FlowioLinkCardEditor extends LitElement {
  readonly instanceList = new EditorInstances(this, () => this.hass, () => this.config);
  static properties = { hass: { attribute: false }, config: { state: true }, error: { state: true } };
  declare hass?: Hass;
  private config?: LinkConfig;
  private error = '';

  setConfig(input: unknown) { this.config = normalizeLinkConfig(input); this.error = ''; }

  private changed(event: CustomEvent) {
    event.stopPropagation();
    try {
      const config = normalizeLinkConfig({ ...(event.detail?.value ?? {}) });
      this.config = config; this.error = '';
      this.dispatchEvent(new CustomEvent('config-changed', { detail: { config }, bubbles: true, composed: true }));
    } catch (error) {
      this.error = error instanceof Error ? error.message : 'Configuration invalide';
    }
  }

  render() {
    if (!this.config || !this.hass) return nothing;
    const schema = [controllerField(this.instanceList.list), designField];
    const labels: Record<string, string> = { controller: 'Instance Flow.io', design: 'Design' };
    return html`${this.error ? html`<p role=alert>${this.error}</p>` : nothing}<p>Lien vers l’interface web du contrôleur (adresse IP publiée par Flow.io), ouvert dans un nouvel onglet.</p><ha-form .hass=${this.hass} .data=${this.config} .schema=${schema} .computeLabel=${(field: { name: string }) => labels[field.name] ?? field.name} @value-changed=${(event: CustomEvent) => this.changed(event)}></ha-form>`;
  }

  static styles = css`:host{display:block}p[role=alert]{color:var(--error-color)}`;
}

if (!customElements.get('flowio-link-card')) customElements.define('flowio-link-card', FlowioLinkCard);
if (!customElements.get('flowio-link-card-editor')) customElements.define('flowio-link-card-editor', FlowioLinkCardEditor);
const registry = window as Window & { customCards?: Array<Record<string, unknown>> };
registry.customCards ??= [];
if (!registry.customCards.some(card => card.type === 'flowio-link-card')) {
  registry.customCards.push({ type: 'flowio-link-card', name: 'Flow.io Lien', description: 'Logo Flow.io et lien vers l’interface web du contrôleur (nouvel onglet).', preview: true });
}
