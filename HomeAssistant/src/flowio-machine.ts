import { LitElement, html, css, svg } from 'lit';
import { PUMP_BODY, PUMP_FAN, PAC_BODY, PAC_FAN } from './machine-art';

/** Disposition de la turbine/du ventilateur dans l'image du corps (pixels de l'image d'origine) ; `origin*` : moyeu de l'hélice, centre de rotation (mesuré sur l'image, en % de l'hélice). */
const LAYOUT = {
  pump: { body: PUMP_BODY, fan: PUMP_FAN, left: 50.93, top: 17.85, size: 48, originX: 50, originY: 50, vector: true },
  heatpump: { body: PAC_BODY, fan: PAC_FAN, left: 27.45, top: 18.04, size: 67, originX: 50, originY: 50, vector: true }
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
      ${art.vector ? this.vectorFan(art, body.width, body.height, 'size' in art ? art.size : fan.width, percent) : html`<img class=fan src=${fan.src} alt="" draggable=false
        style=${`left:${percent(art.left, body.width)};top:${percent(art.top, body.height)};width:${percent(fan.width, body.width)};transform-origin:${art.originX}% ${art.originY}%`}>`}
    </div>`;
  }

  /** Turbine dessinée en vectoriel : six pales identiques, donc parfaitement symétriques autour du moyeu. */
  private vectorFan(art: { left: number; top: number; originX: number; originY: number }, bodyWidth: number, bodyHeight: number, fanWidth: number, percent: (value: number, total: number) => string) {
    const blades = [0, 60, 120, 180, 240, 300].map(angle => svg`<path class=blade transform=${`rotate(${angle})`} d="M5 -5 C3 -27 23 -43 40 -33 C38 -19 28 -5 17 6 C11 10 5 6 5 -5 Z"></path>`);
    return html`<svg class=fan viewBox="-50 -50 100 100" aria-hidden=true
      style=${`left:${percent(art.left, bodyWidth)};top:${percent(art.top, bodyHeight)};width:${percent(fanWidth, bodyWidth)};transform-origin:${art.originX}% ${art.originY}%`}>
      <defs>
        <radialGradient id=fan-blade cx=0 cy=0 r=46 gradientUnits=userSpaceOnUse><stop offset=0 stop-color="#9fe4ff"/><stop offset=.55 stop-color="#2aa0ff"/><stop offset=1 stop-color="#0a55d8"/></radialGradient>
        <radialGradient id=fan-hub cx=-2 cy=-3 r=10><stop offset=0 stop-color="#d8f5ff"/><stop offset=.6 stop-color="#37b0ff"/><stop offset=1 stop-color="#0d6ad6"/></radialGradient>
      </defs>
      <circle r=50 fill="#040b14"></circle>
      ${blades}
      <circle r=10.5 fill="#1e7fd8" opacity=.55></circle>
      <circle r=8 fill="url(#fan-hub)" stroke="#bfe8ff" stroke-width=1></circle>
    </svg>`;
  }

  static styles = css`
    :host{display:block;width:100%;max-width:160px}
    .machine{position:relative;width:100%}
    img{display:block;-webkit-user-drag:none;user-select:none}
    .body{width:100%;height:100%}
    .fan{position:absolute;aspect-ratio:1;height:auto}
    .blade{fill:url(#fan-blade);stroke:#0b3f9e;stroke-width:.8}
    :host([running]) .fan{animation:flowio-spin 1.1s linear infinite}
    @keyframes flowio-spin{to{transform:rotate(360deg)}}
    @media (prefers-reduced-motion:reduce){:host([running]) .fan{animation:none}}
  `;
}
if (!customElements.get('flowio-machine')) customElements.define('flowio-machine', FlowioMachine);
