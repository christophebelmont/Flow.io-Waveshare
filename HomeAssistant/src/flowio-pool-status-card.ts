import { html, css, nothing } from 'lit';
import { designClass } from './design';
import { InstanceController } from './instance';
import { FlowioSectionElement } from './section-element';
import type { Hass } from './model';
import { normalizePoolStatusConfig, poolStatus, statusDescription, type PoolStatusConfig, type StatusTone } from './pool-status-model';

const STATUS_ICONS: Record<StatusTone, string> = { ok: 'mdi:check', alert: 'mdi:exclamation-thick', unknown: 'mdi:help' };

/** État du bassin : état général et phrase du mode de fonctionnement, comme le bandeau d'accueil de l'interface web. */
class FlowioPoolStatusCard extends FlowioSectionElement {
  readonly instanceResolver = new InstanceController(this, () => this.hass, () => this.config);
  static properties = { hass: { attribute: false }, config: { state: true } };
  declare hass?: Hass;
  private config?: PoolStatusConfig;

  static getStubConfig() { return normalizePoolStatusConfig({}); }
  setConfig(input: unknown) { this.config = normalizePoolStatusConfig(input); }
  getCardSize() { return 2; }

  protected renderSection() {
    const config = this.config, hass = this.hass;
    if (!config || !hass) return html`<ha-card><div class=body>En attente de Home Assistant…</div></ha-card>`;
    const status = poolStatus(hass, config.instance), description = statusDescription(hass, config.instance);
    return html`<ha-card class=${designClass(config)}><div class=body data-tone=${status.tone}>
      <span class=kicker>État du bassin</span>
      <div class=state aria-live=polite><span class=badge><ha-icon .icon=${STATUS_ICONS[status.tone]} aria-hidden=true></ha-icon></span><strong>${status.label}</strong></div>
      ${description ? html`<p class=description>${description}</p>` : nothing}
    </div></ha-card>`;
  }

  static styles = css`
    :host{display:block;container-type:inline-size;color:var(--primary-text-color);font-family:var(--ha-font-family-body,inherit)}
    ha-card{overflow:hidden}
    .body{--tone:var(--secondary-text-color);position:relative;z-index:1;padding:20px 16px 28px}
    .body[data-tone=ok]{--tone:var(--success-color,#2e7d32)}
    .body[data-tone=alert]{--tone:var(--error-color,#b3261e)}
    .kicker{display:block;font-size:calc(.68rem * var(--flowio-font-scale, 1.32));font-weight:700;letter-spacing:.12em;text-transform:uppercase;color:var(--secondary-text-color)}
    .state{display:flex;align-items:center;gap:14px;margin-top:10px}
    .badge{flex:0 0 36px;box-sizing:border-box;display:inline-flex;align-items:center;justify-content:center;width:36px;height:36px;border:1px solid var(--tone);border-radius:50%;color:var(--tone);background:color-mix(in srgb,var(--tone) 18%,transparent)}
    .badge ha-icon{--mdc-icon-size:20px}
    strong{min-width:0;font-size:calc(1.35rem * var(--flowio-font-scale, 1.32));font-weight:700;line-height:1.2;overflow-wrap:anywhere}
    .description{margin:12px 0 0;font-size:calc(.82rem * var(--flowio-font-scale, 1.32));line-height:1.5;color:var(--secondary-text-color)}
    ha-card.flowio .kicker{color:#8fd3f4}
    ha-card.flowio .body[data-tone=ok]{--tone:#5fe0a8}
    ha-card.flowio .body[data-tone=alert]{--tone:#ffb4ab}
  `;
}

if (!customElements.get('flowio-pool-status-card')) customElements.define('flowio-pool-status-card', FlowioPoolStatusCard);
