import { LitElement, html, css } from 'lit';
import { PUMP_BODY, PUMP_FAN, PAC_BODY, PAC_FAN } from './machine-art';

/** Disposition de la turbine/du ventilateur dans l'image du corps (pixels de l'image d'origine) ; `origin*` : moyeu de l'hélice, centre de rotation (mesuré sur l'image, en % de l'hélice). */
const LAYOUT = {
  pump: { body: PUMP_BODY, fan: PUMP_FAN, left: 51.02, top: 17.8, originX: 49.8, originY: 50.1 },
  heatpump: { body: PAC_BODY, fan: PAC_FAN, left: 28.05, top: 20.4, originX: 51.4, originY: 48.6 }
} as const;

/**
 * Pompe ou pompe à chaleur du skin Anim ; la turbine (ou le ventilateur) tourne quand l'équipement fonctionne.
 * Un seul composant et une seule animation pour toutes les cartes.
 */
export class FlowioMachine extends LitElement {
  static properties = { kind: { type: String, reflect: true }, running: { type: Boolean, reflect: true }, label: { type: String } };
  kind: 'pump' | 'heatpump' = 'pump';
  running = false;
  label = '';

  render() {
    const art = LAYOUT[this.kind] ?? LAYOUT.pump, { body, fan } = art;
    const percent = (value: number, total: number) => `${(value / total * 100).toFixed(2)}%`;
    return html`<div class=machine role=img aria-label=${`${this.label}${this.running ? ' : en marche' : ''}`} style=${`aspect-ratio:${body.width}/${body.height}`}>
      <img class=body src=${body.src} alt="" draggable=false>
      <img class=fan src=${fan.src} alt="" draggable=false
        style=${`left:${percent(art.left, body.width)};top:${percent(art.top, body.height)};width:${percent(fan.width, body.width)};transform-origin:${art.originX}% ${art.originY}%`}>
    </div>`;
  }

  static styles = css`
    :host{display:block;width:100%;max-width:160px}
    .machine{position:relative;width:100%}
    img{display:block;-webkit-user-drag:none;user-select:none}
    .body{width:100%;height:100%}
    .fan{position:absolute;aspect-ratio:1;height:auto}
    :host([running]) .fan{animation:flowio-spin 1.1s linear infinite}
    @keyframes flowio-spin{to{transform:rotate(360deg)}}
    @media (prefers-reduced-motion:reduce){:host([running]) .fan{animation:none}}
  `;
}
if (!customElements.get('flowio-machine')) customElements.define('flowio-machine', FlowioMachine);
