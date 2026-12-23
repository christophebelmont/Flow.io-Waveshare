import './flowio-machine';
import { LitElement, html, css, nothing, svg, type TemplateResult } from 'lit';
import { designClass, designField } from './design';
import { entityId, meterEntity, type Measurement, type Role } from './entities';
import { arcMarker, bandPath, pressureQuality, qualityFor, type GaugeQuality } from './gauge-quality';
import { numericValue, userScale } from './gauge-model';
import { gaugeUnit } from './header-model';
import { EditorInstances, InstanceController, controllerField } from './instance';
import { FlowioSectionElement } from './section-element';
import { entityFor } from './instance-registry';
import { available, type Hass } from './model';
import { ACCESSORIES, fraction, flowLitresPerMinute, meterDigits, meterLitres, normalizeSynopticConfig, serializeSynopticConfig, showKey, visibleButtons, type SynopticConfig } from './synoptic-model';
import { LOGO_FLOWIO_BANNER_DARK, LOGO_FLOWIO_BANNER_LIGHT } from './logo-art';
import { webAddress } from './link-model';
import { deviceMetricId, speedUnit } from './serial-device-model';

const START = 135, SPAN = 270;
const PIPE_Y = 268;
/** Niveau des machines (pompe, PAC) : celui des cuves, sous le bord du bassin. */
const GAP = 34, HEIGHT = 450;
/** Polyligne à angles droits dont les coins sont arrondis (rayon limité à la moitié des segments voisins). */
function roundedPath(points: Array<[number, number]>, radius: number): string {
  let d = `M${points[0][0]} ${points[0][1]}`;
  for (let i = 1; i < points.length - 1; i++) {
    const [px, py] = points[i - 1], [x, y] = points[i], [nx, ny] = points[i + 1];
    const before = Math.hypot(x - px, y - py), after = Math.hypot(nx - x, ny - y);
    const r = Math.min(radius, before / 2, after / 2);
    const ax = x + (px - x) / before * r, ay = y + (py - y) / before * r;
    const bx = x + (nx - x) / after * r, by = y + (ny - y) / after * r;
    d += ` L${ax} ${ay} Q${x} ${y} ${bx} ${by}`;
  }
  const [lx, ly] = points[points.length - 1];
  return d + ` L${lx} ${ly}`;
}

/** Hauteur du dessin : on retranche le vide quand rien n'est affiché sous la canalisation. */
function sceneHeight(show: Record<string, boolean>): number {
  if (show.ph_dosing || show.orp_dosing || show.filtration || show.heater || show.filling) return HEIGHT;
  if (show.pressure || show.meter) return 350;
  return 322;
}
/** Axe des raccords de la pompe (entrée et sortie), mesuré sur l'image : 7,5 unités au-dessus du centre de la machine. */
const LINE_Y = 337.5;
const MACH_Y = 345, PUMP_X = 436, PAC_X = 598, MODE_X = 510;

/**
 * Synoptique de la piscine : le bassin et ses cadrans, la canalisation avec les doseurs, la pompe, la PAC et le compteur,
 * puis une rangée de boutons. Les valeurs viennent des entités de l'instance ; les accessoires s'activent un à un.
 */
class FlowioSynopticCard extends FlowioSectionElement {
  readonly instanceResolver = new InstanceController(this, () => this.hass, () => this.config);
  static properties = { hass: { attribute: false }, config: { state: true }, awaiting: { state: true } };
  /** Commandes envoyées dont le firmware n'a pas encore confirmé le nouvel état (id → état attendu). */
  private awaiting = new Map<string, boolean>();
  declare hass?: Hass;
  private config?: SynopticConfig;

  static getConfigElement() { return document.createElement('flowio-synoptic-card-editor'); }
  static getStubConfig() { return normalizeSynopticConfig({}); }
  setConfig(input: unknown) { this.config = normalizeSynopticConfig(input); }
  getCardSize() { return 7; }
  getGridOptions() { return { columns: 12, min_columns: 6 }; }

  private state(id: string) { return this.hass?.states[id]; }
  private number(id: string): number | undefined {
    const state = this.state(id);
    return state && available(state) ? numericValue(state.state) : undefined;
  }
  private on(id: string): boolean | undefined {
    const state = this.state(id);
    return state && available(state) ? state.state === 'on' : undefined;
  }
  private more(id: string) {
    if (this.state(id)) this.dispatchEvent(new CustomEvent('hass-more-info', { detail: { entityId: id }, bubbles: true, composed: true }));
  }
  private toggle(id: string) {
    const current = this.on(id);
    if (current === undefined) return;
    this.awaiting = new Map(this.awaiting).set(id, !current);
    window.setTimeout(() => this.settle(id), 12000);
    this.hass!.callService('switch', current ? 'turn_off' : 'turn_on', { entity_id: id }).catch((error: unknown) => {
      this.settle(id);
      const message = error instanceof Error ? error.message : String(error);
      this.dispatchEvent(new CustomEvent('hass-notification', { detail: { message: `Commande refusée (${id}) : ${message}` }, bubbles: true, composed: true }));
    });
  }
  private settle(id: string) {
    if (!this.awaiting.has(id)) return;
    const next = new Map(this.awaiting); next.delete(id); this.awaiting = next;
  }
  /** Le firmware a confirmé l'état attendu : fin de l'attente. */
  protected willUpdate() {
    for (const [id, expected] of this.awaiting) if (this.on(id) === expected) this.settle(id);
  }
  private pending(id: string): string { return this.awaiting.has(id) ? 'true' : 'false'; }
  private entity(role: Role): string { return entityId(this.config!.instance, role); }

  /** Cadran de 270° (zones de qualité du firmware pour le pH et l'ORP, zones Nextion pour la pression). */
  private gauge(cx: number, cy: number, size: number, role: Measurement, label: string): TemplateResult {
    const id = this.entity(role), state = this.state(id), value = this.number(id), scale = userScale(role, undefined, state?.attributes);
    const quality: GaugeQuality | undefined = value === undefined ? undefined
      : role === 'pressure' ? pressureQuality(value, scale.min, scale.max) : qualityFor(role, value, scale.min, scale.max);
    const unit = role === 'ph' ? '' : gaugeUnit(role, state?.attributes.unit_of_measurement);
    const marker = value === undefined ? undefined : arcMarker(value, scale.min, scale.max, 50, START, SPAN);
    const k = size / 120;
    return svg`<g class=gauge transform=${`translate(${cx - size / 2} ${cy - size / 2}) scale(${k})`} role=button tabindex=0 aria-label=${`${label} : ${value ?? 'indisponible'}`}
        @click=${() => this.more(id)} @keydown=${(e: KeyboardEvent) => { if (e.key === 'Enter') this.more(id); }}>
      <circle class=gauge-rim cx=60 cy=60 r=59></circle>
      <circle class=gauge-plate cx=60 cy=60 r=55></circle>
      <path class=gauge-gloss d="M16 48 A46 46 0 0 1 60 14"></path>
      <path class=gauge-track d=${bandPath(scale.min, scale.max, scale.min, scale.max, 46, START, SPAN)}></path>
      ${quality?.bands.map(band => svg`<path class=${`band band-${band.tone}`} d=${bandPath(band.from, band.to, scale.min, scale.max, 46, START, SPAN)}></path>`) ?? nothing}
      ${marker ? svg`<circle class=gauge-marker cx=${marker.x} cy=${marker.y} r=5.5></circle>` : nothing}
      <text class=gauge-value x=60 y=66 text-anchor=middle>${value === undefined ? '—' : state!.state}</text>
      ${unit ? svg`<text class=gauge-unit x=60 y=82 text-anchor=middle>${unit}</text>` : nothing}
      <text class=gauge-label x=60 y=108 text-anchor=middle>${label}</text>
    </g>`;
  }

  /** Pompe doseuse péristaltique (tête transparente, rotor qui tourne à l'injection, bouton marche/arrêt) et bidon gradué. */
  private doser(x: number, pumpRole: Role, tankRole: Role, label: string, color: string): TemplateResult {
    const pump = this.entity(pumpRole), tank = this.entity(tankRole), running = this.on(pump), percent = this.number(tank);
    const level = fraction(percent, 0, 100) ?? 0, low = percent !== undefined && percent < 20;
    const BOTTOM = 380, HEIGHT = 61, top = BOTTOM - HEIGHT * level, id = `tank-${label.toLowerCase()}`;
    const outline = `M${x - 30} 331 Q${x - 30} 322 ${x - 20} 319 L${x - 10} 313 V308 H${x + 10} V313 L${x + 20} 319 Q${x + 30} 322 ${x + 30} 331 V372 Q${x + 30} 380 ${x + 22} 380 H${x - 22} Q${x - 30} 380 ${x - 30} 372 Z`;
    const wave = `M${x - 44} ${top} q11 -4 22 0 t22 0 t22 0 t22 0 t22 0 V392 H${x - 44} Z`;
    return svg`<g class=doser data-running=${running === true ? 'true' : 'false'} data-low=${low ? 'true' : 'false'} style=${`--dose:${color}`}>
      <g role=button tabindex=0 aria-label=${`Pompe ${label}`} @click=${() => this.more(pump)}>
        <rect class=doser-body x=${x - 24} y=190 width=48 height=60 rx=9></rect>
        <text class=doser-label x=${x} y=184 text-anchor=middle>${label}</text>
        <circle class=doser-head cx=${x} cy=209 r=14></circle>
        <g class=rotor transform=${`translate(${x} 209)`}>
          <g class=rotor-spin>
            <path class=rotor-arm d="M0 0 L0 -8 M0 0 L6.9 4 M0 0 L-6.9 4"></path>
            <circle class=roller cx=0 cy=-8 r=2.6></circle><circle class=roller cx=6.9 cy=4 r=2.6></circle><circle class=roller cx=-6.9 cy=4 r=2.6></circle>
          </g>
          <circle class=rotor-hub r=2.4></circle>
        </g>
        <path class=doser-gloss d=${`M${x - 10} 199 a14 14 0 0 1 12 -3`}></path>
      </g>
      <g class=power data-pending=${this.pending(pump)} data-state=${running === undefined ? 'unknown' : running ? 'on' : 'off'} role=button tabindex=0 aria-label=${`Pompe ${label} : ${running === undefined ? 'indisponible' : running ? 'marche' : 'arrêt'}`}
          @click=${(e: Event) => { e.stopPropagation(); this.toggle(pump); }} @keydown=${(e: KeyboardEvent) => { if (e.key === 'Enter') this.toggle(pump); }}>
        <circle class=power-disc cx=${x} cy=236 r=9></circle>
        <path class=power-icon d=${`M${x} 230 v5.5 M${x - 4} 232 a5.5 5.5 0 1 0 8 0`}></path>
      </g>
      <path class=hose d=${`M${x} 250 V 298`}></path>
      ${running === true ? svg`<circle class=drop cx=${x} cy=250 r=2.4></circle>` : nothing}
      <g role=button tabindex=0 aria-label=${`Bidon ${label}`} @click=${() => this.more(tank)}>
        <ellipse class=shadow cx=${x} cy=382 rx=34 ry=4.5></ellipse>
        <clipPath id=${id}><path d=${outline}></path></clipPath>
        <rect class=cap x=${x - 12} y=297 width=24 height=11 rx=3></rect>
        <path class=tank d=${outline}></path>
        <g clip-path=${`url(#${id})`}>
          <path class=liquid d=${wave}></path>
          <rect class=glass x=${x - 25} y=322 width=5 height=52 rx=2.5></rect>
          ${[0.25, 0.5, 0.75].map(mark => svg`<path class=tick d=${`M${x + 21} ${BOTTOM - HEIGHT * mark} h9`}></path>`)}
        </g>
        <path class=tank-outline d=${outline}></path>
        <text class=tank-name x=${x} y=346 text-anchor=middle>${label}</text>
        <text class=tank-text x=${x} y=368 text-anchor=middle>${percent === undefined ? '—' : `${Math.round(percent)}%`}</text>
      </g>
    </g>`;
  }

  /** Canard de bain jaune brillant posé sur l'eau (l'œil cligne). */
  private duck(x: number, y: number): TemplateResult {
    return svg`<g transform=${`translate(${x} ${y}) scale(.72)`}><g class=float style="animation-delay:-1s">
      <ellipse class=ripple cx=0 cy=17 rx=34 ry=6></ellipse>
      <path class=duck-tail d="M-22 4 C-34 -2 -34 -16 -26 -18 C-26 -10 -20 -6 -14 -6 Z"></path>
      <path class=duck-body d="M-27 6 C-27 -4 -14 -12 2 -12 C20 -12 29 -2 26 7 C24 15 8 18 -6 18 C-20 18 -27 14 -27 6 Z"></path>
      <path class=duck-wing d="M-6 4 C2 -5 16 -3 18 5 C12 12 0 12 -6 4 Z"></path>
      <circle class=duck-head cx=14 cy=-14 r=13></circle>
      <path class=duck-beak d="M24 -14 C34 -16 38 -11 36 -8 C32 -6 26 -7 23 -9 Z"></path>
      <path class=duck-beak-line d="M24 -11 C28 -10 32 -10 35 -10"></path>
      <circle class=eye cx=19 cy=-18 r=2.4></circle>
      <circle class=eye-shine cx=19.8 cy=-18.8 r=.8></circle>
      <ellipse class=duck-shine cx=9 cy=-22 rx=4.5 ry=2.2 transform="rotate(-25 9 -22)"></ellipse>
      <ellipse class=duck-shine-2 cx=-12 cy=2 rx=6 ry=2.2 transform="rotate(-20 -12 2)"></ellipse>
    </g></g>`;
  }

  /** Bouée flamant rose gonflable : anneau brillant, cou en S, bec à bout noir ; l'œil cligne. */
  private flamingo(x: number, y: number): TemplateResult {
    return svg`<g transform=${`translate(${x} ${y})`}><g class=float>
      <ellipse class=ripple cx=0 cy=17 rx=42 ry=6></ellipse>
      <path class=fl-tail d="M27 2 C34 -6 40 -4 43 -9 C43 -1 41 6 31 9 Z"></path>
      <path class=fl-tail-2 d="M29 4 C35 0 40 2 43 -1"></path>
      <ellipse class=ring-out cx=0 cy=8 rx=34 ry=12></ellipse>
      <ellipse class=ring-in cx=0 cy=7 rx=20 ry=6></ellipse>
      <path class=ring-light d="M-30 3 A33 10 0 0 1 -8 -2"></path>
      <path class=ring-seam d="M-14 18 q-8 -2 -14 -8 M14 18 q8 -2 14 -8"></path>
      <path class=fl-neck-out d="M-22 4 C-42 -6 -38 -36 -19 -37 C-6 -38 -3 -26 -10 -21"></path>
      <path class=fl-neck-in d="M-22 4 C-42 -6 -38 -36 -19 -37 C-6 -38 -3 -26 -10 -21"></path>
      <circle class=fl-head cx=-10 cy=-22 r=6.5></circle>
      <path class=fl-beak d="M-14.5 -24 C-24 -23 -25 -14 -21 -10 C-19 -15 -14 -17 -11 -17 Z"></path>
      <path class=fl-beak-tip d="M-23.6 -14.5 C-21 -17 -18.5 -17 -17.2 -16.5 C-19 -14 -21 -11 -21 -10 C-22.5 -11.2 -23.3 -13 -23.6 -14.5 Z"></path>
      <circle class=eye cx=-8.5 cy=-24.5 r=1.9></circle>
      <circle class=eye-shine cx=-8 cy=-25 r=.6></circle>
    </g></g>`;
  }

  /** Plaque « MODE » posée au-dessus de la PAC, comme sur l'écran Nextion. */
  private modePlate(x: number, mode: string, target: string): TemplateResult {
    return svg`<g class=mode-plate role=button tabindex=0 aria-label=${`Mode : ${mode}`} @click=${() => this.more(target)}>
      <rect class=mode-frame x=${x - 72} y=182 width=144 height=28 rx=6></rect>
      <rect class=mode-label-bg x=${x - 66} y=187 width=48 height=18 rx=4></rect>
      <text class=mode-label x=${x - 42} y=200 text-anchor=middle>MODE</text>
      <text class=mode-value x=${x + 22} y=202 text-anchor=middle>${mode}</text>
      <circle class=mode-dot cx=${x + 62} cy=196 r=3></circle>
    </g>`;
  }

  /** Écran du carter de la pompe : bouton marche/arrêt, vitesse et débit. */
  private pumpScreen(x: number, id: string, rpm?: string, flow?: string): TemplateResult {
    const on = this.on(id), readings = rpm !== undefined && flow !== undefined;
    return svg`<g class=pump-screen data-state=${on === undefined ? 'unknown' : on ? 'on' : 'off'}>
      <rect class=screen-box x=${x - 72} y=176 width=${readings ? 144 : 44} height=40 rx=7></rect>
      <g class=power data-pending=${this.pending(id)} role=button tabindex=0 aria-label=${`Filtration : ${on === undefined ? 'indisponible' : on ? 'marche' : 'arrêt'}`}
          @click=${() => this.toggle(id)} @keydown=${(e: KeyboardEvent) => { if (e.key === 'Enter') this.toggle(id); }}>
        <circle class=power-disc cx=${x - 54} cy=196 r=14></circle>
        <path class=power-icon d=${`M${x - 54} 187 v8 M${x - 60.5} 190 a9 9 0 1 0 13 0`}></path>
      </g>
      ${readings ? svg`      <g role=button tabindex=0 aria-label="Vitesse et débit de la pompe" @click=${() => this.more(id)}>
        <text class=screen-right x=${x + 66} y=192 text-anchor=end>${rpm}</text>
        <text class=screen-right x=${x + 66} y=209 text-anchor=end>${flow}</text>
      </g>` : nothing}
    </g>`;
  }

  /** Température extérieure, dans le coin supérieur droit. */
  private airChip(): TemplateResult {
    const id = this.entity('air_temperature'), state = this.state(id), value = this.number(id);
    const unit = gaugeUnit('air_temperature', state?.attributes.unit_of_measurement);
    return svg`<g class=air role=button tabindex=0 aria-label=${`Température extérieure : ${value ?? 'indisponible'}`} @click=${() => this.more(id)}>
      <rect class=air-box x=672 y=2 width=126 height=34 rx=17></rect>
      <text class=air-label x=690 y=24>Ext.</text>
      <text class=air-value x=788 y=26 text-anchor=end>${value === undefined ? '—' : state!.state + unit}</text>
    </g>`;
  }

  /** Pastille d'état d'un équipement commandable (LED, nom, ON/OFF). */
  private pill(x: number, id: string, label: string): TemplateResult {
    const on = this.on(id);
    return svg`<g class=pill data-state=${on === undefined ? 'unknown' : on ? 'on' : 'off'} role=button tabindex=0 aria-label=${`${label} : ${on === undefined ? 'indisponible' : on ? 'marche' : 'arrêt'}`}
        @click=${() => this.toggle(id)} @keydown=${(e: KeyboardEvent) => { if (e.key === 'Enter') this.toggle(id); }}>
      <rect class=pill-box x=${x - 78} y=330 width=156 height=44 rx=22></rect>
      <circle class=led cx=${x - 52} cy=352 r=8></circle>
      <text class=pill-label x=${x + 8} y=358 text-anchor=middle>${label}</text>
      <text class=pill-state x=${x} y=398 text-anchor=middle>${on === undefined ? '—' : on ? 'ON' : 'OFF'}</text>
    </g>`;
  }

  private meter(cx: number): TemplateResult {
    const instance = this.config!.instance, totalState = this.state(meterEntity(instance, 'total', this.config!.meter_input)), flowId = meterEntity(instance, 'flow', this.config!.meter_input);
    const litres = meterLitres(totalState && available(totalState) ? numericValue(totalState.state) : undefined, String(totalState?.attributes.unit_of_measurement ?? ''));
    const digits = meterDigits(litres, 9);
    const open = () => this.more(meterEntity(instance, 'total', this.config!.meter_input));
    return svg`<g class=meter role=button tabindex=0 aria-label="Compteur d’eau" @click=${open}>
      <circle class=meter-body cx=${cx} cy=${PIPE_Y - 4} r=52></circle>
      <text class=meter-title x=${cx} y=${PIPE_Y - 26} text-anchor=middle>Compteur d’eau</text>
      <rect class=meter-window x=${cx - 46} y=${PIPE_Y - 14} width=92 height=26 rx=3></rect>
      <text class=meter-digits x=${cx} y=${PIPE_Y + 5} text-anchor=middle>${digits.slice(0, 6)}<tspan class=meter-red>${digits.slice(6)}</tspan></text>
    </g>`;
  }

  /** Tuyau métallique et translucide : parois en couches, eau qui coule dans l'âme quand `running`. */
  private tube(d: string, running: boolean, flow = true): TemplateResult {
    return svg`<g class=tube>
      <path class=tube-shell d=${d}></path>
      <path class=tube-wall d=${d}></path>
      <path class=tube-glass d=${d}></path>
      <path class=tube-core d=${d}></path>
      ${flow ? svg`<path class=pipe-flow data-running=${running ? 'true' : 'false'} d=${d}></path>` : nothing}
    </g>`;
  }

  /** Parcours de l'eau : du bassin (à gauche) vers la canalisation, les machines, puis retour au bassin (à droite), coins arrondis. */
  private circuit(machines: boolean): string {
    const points: Array<[number, number]> = [[70, 104], [70, PIPE_Y]];
    if (machines) points.push([322, PIPE_Y], [322, LINE_Y], [673, LINE_Y], [673, PIPE_Y]);
    points.push([742, PIPE_Y], [742, 96]);
    return roundedPath(points, 18);
  }


  /** Vanne de remplissage (sortie « Remplissage ») sous le compteur d'eau : clic = ouvrir / fermer. */
  private valve(cx: number): TemplateResult {
    const id = this.entity('filling'), open = this.on(id);
    return svg`<g class=valve data-pending=${this.pending(id)} data-state=${open === undefined ? 'unknown' : open ? 'open' : 'closed'} role=button tabindex=0 aria-label=${`Vanne de remplissage : ${open === undefined ? 'indisponible' : open ? 'ouverte' : 'fermée'}`}
        @click=${() => this.toggle(id)} @keydown=${(e: KeyboardEvent) => { if (e.key === 'Enter') this.toggle(id); }}>
      ${this.tube(`M${cx} 316 V 392`, false, false)}
      <path class=valve-body d=${`M${cx - 16} 336 L${cx + 16} 356 V336 L${cx - 16} 356 Z`}></path>
      <path class=valve-stem d=${`M${cx} 346 V 328`}></path>
      <rect class=valve-handle x=${cx - 13} y=322 width=26 height=7 rx=3></rect>
      <text class=valve-label x=${cx} y=378 text-anchor=middle>Remplissage</text>
    </g>`;
  }

  private button(kind: 'lights' | 'alerts' | 'robot' | 'settings'): TemplateResult {
    const hass = this.hass!;
    if (kind === 'settings') {
      const ip = hass.states[entityFor(this.config!.instance, 'sensor', 'wifi_ip')], address = ip && available(ip) ? webAddress(ip.state) : undefined;
      return address
        ? html`<a class=action href=${address} target=_blank rel="noopener noreferrer"><ha-icon icon="mdi:cog-outline" aria-hidden=true></ha-icon>Réglages</a>`
        : html`<span class=action aria-disabled=true><ha-icon icon="mdi:cog-outline" aria-hidden=true></ha-icon>Réglages</span>`;
    }
    if (kind === 'alerts') {
      const id = this.entity('alarm_active'), active = this.on(id), count = this.number(this.entity('alarm_count'));
      return html`<button type=button class=action data-tone=${active === undefined ? 'unknown' : active ? 'alert' : 'ok'} @click=${() => this.more(id)}>
        <ha-icon icon=${active ? 'mdi:alert-outline' : 'mdi:check-circle-outline'} aria-hidden=true></ha-icon>Alertes${active && count ? ` · ${count}` : ''}</button>`;
    }
    const id = this.entity(kind === 'lights' ? 'lighting' : 'robot'), on = this.on(id);
    return html`<button type=button class=action data-pending=${this.pending(id)} data-on=${on === true ? 'true' : 'false'} ?disabled=${on === undefined} @click=${() => this.toggle(id)}>
      <ha-icon icon=${kind === 'lights' ? 'mdi:lightbulb-outline' : 'mdi:robot-vacuum'} aria-hidden=true></ha-icon>${kind === 'lights' ? 'Éclairage' : 'Robot'}</button>`;
  }

  /** Machine animée (hélice qui tourne), posée sur la canalisation en pourcentages du dessin ; `power` rend cliquable le bouton dessiné sur la machine. */
  private machine(kind: 'pump' | 'heatpump', x: number, width: number, running: boolean, label: string, power?: string, screen?: string, screenTarget?: string) {
    const on = power ? this.on(power) : undefined;
    const height = width * (kind === 'pump' ? 92 : 104) / 146;
    /* Les raccords de la pompe sont à 39 / 92 de sa hauteur, ceux de la PAC à mi-hauteur : on aligne les deux sur LINE_Y. */
    const centre = kind === 'pump' ? LINE_Y + height * (0.5 - 39 / 92) : LINE_Y + height * (0.5 - 51.5 / 104);
    return html`<div class=machine-slot style=${`left:${((x - width / 2) / 800 * 100).toFixed(3)}%;top:${((centre + GAP - height / 2) / sceneHeight(this.config!.show) * 100).toFixed(3)}%;width:${(width / 800 * 100).toFixed(3)}%`}>
      <flowio-machine class=machine kind=${kind} label=${label} .running=${running}></flowio-machine>
      ${screen ? html`<button type=button class=machine-screen aria-label=${`Consigne : ${screen}`} @click=${() => this.more(screenTarget!)}>${screen}</button>` : nothing}
      ${power ? html`<button type=button class=hotspot data-pending=${this.pending(power)} data-state=${on === undefined ? 'unknown' : on ? 'on' : 'off'} aria-label=${`${label} : ${on === undefined ? 'indisponible' : on ? 'marche, arrêter' : 'arrêt, démarrer'}`} @click=${() => this.toggle(power)}></button>` : nothing}
    </div>`;
  }

  protected renderSection() {
    const config = this.config, hass = this.hass;
    if (!config || !hass) return html`<ha-card><div class=body>En attente de Home Assistant…</div></ha-card>`;
    const show = config.show, water = this.number(this.entity('water_temperature')), waterState = this.state(this.entity('water_temperature'));
    const filtrationOn = this.on(this.entity('filtration')) === true, heaterOn = this.on(this.entity('heater')) === true;
    const buttons = visibleButtons(config);
    const dark = (config as { design?: string }).design !== 'standard' || hass.themes?.darkMode === true;
    const instance = config.instance, setpointId = entityFor(instance, 'number', 'pd7_setpoint'), setpoint = this.number(setpointId);
    const modeState = this.state(entityFor(instance, 'select', 'pl_operating_mode'));
    const mode = modeState && available(modeState) ? modeState.state.toUpperCase() : 'MODE';
    const rpm = this.number(deviceMetricId(instance, 0, 1));
    const flowState = this.state(config.flow_entity || meterEntity(instance, 'flow', config.flow_input));
    const flowValue = flowLitresPerMinute(flowState && available(flowState) ? numericValue(flowState.state) : undefined, String(flowState?.attributes.unit_of_measurement ?? ''));
    const flowText = flowValue === undefined ? undefined : `${flowValue} l/min`;
    const waterText = water === undefined ? '—' : waterState!.state + gaugeUnit('water_temperature', waterState!.attributes.unit_of_measurement);
    return html`<ha-card class=${designClass(config)}><div class=body>
      <div class=scene style=${`aspect-ratio:800/${sceneHeight(show)}`}>
        <svg viewBox=${`0 0 800 ${sceneHeight(show)}`} role=group aria-label="Synoptique de la piscine">
          <defs>
            <radialGradient id=duck-grad cx=.35 cy=.3 r=.9><stop offset=0 stop-color="#fff2a0"/><stop offset=.45 stop-color="#ffd23f"/><stop offset=1 stop-color="#e8a800"/></radialGradient>
            <linearGradient id=beak-grad x1=0 y1=0 x2=0 y2=1><stop offset=0 stop-color="#ffa64d"/><stop offset=1 stop-color="#e86a10"/></linearGradient>
            <linearGradient id=ring-grad x1=0 y1=0 x2=0 y2=1><stop offset=0 stop-color="#ffb3d1"/><stop offset=.5 stop-color="#ff6aa5"/><stop offset=1 stop-color="#e0558f"/></linearGradient>
            <linearGradient id=water x1=0 y1=0 x2=1 y2=1><stop offset=0 stop-color="#2cc2f5"/><stop offset=1 stop-color="#0c76c0"/></linearGradient>
          </defs>
          ${show.logo ? svg`<image class=logo href=${dark ? LOGO_FLOWIO_BANNER_DARK : LOGO_FLOWIO_BANNER_LIGHT} x=6 y=0 width=132 height=40 preserveAspectRatio="xMinYMin meet"><title>Flow.io</title></image>` : nothing}
          <g transform=${`translate(0 ${GAP})`}>
            ${this.tube(this.circuit(show.filtration || show.heater), filtrationOn)}
          </g>
          <g class=pool>
            <ellipse class=pool-rim cx=400 cy=104 rx=372 ry=84></ellipse>
            <ellipse class=pool-tiles cx=400 cy=104 rx=372 ry=84></ellipse>
            <ellipse class=pool-water cx=400 cy=104 rx=350 ry=64 fill=url(#water)></ellipse>
            <path class=pool-wave d="M120 110 q40 -14 80 0 t80 0 M520 98 q40 -14 80 0 t80 0 M300 142 q50 -14 100 0 t100 0"></path>
            <g class=thermo transform="translate(331 99) scale(.6)"><rect x=-6 y=0 width=12 height=44 rx=6></rect><circle cx=0 cy=50 r=13></circle></g>
            ${this.duck(286, 66)}
            ${this.flamingo(486, 66)}
            <text class=pool-temp x=414 y=132 text-anchor=middle>${waterText}</text>
          </g>
          ${show.ph ? this.gauge(185, 108, 150, 'ph', 'pH') : nothing}
          ${show.orp ? this.gauge(615, 108, 150, 'orp', 'ORP') : nothing}
          <g class=lower transform=${`translate(0 ${GAP})`}>
          ${show.pressure ? this.gauge(70, PIPE_Y - 6, 120, 'pressure', 'Pression') : nothing}
          ${show.ph_dosing ? this.doser(172, 'ph_pump', 'ph_tank_percent', 'pH', '#3b9cff') : nothing}
          ${show.orp_dosing ? this.doser(252, 'disinfection_pump', 'disinfection_tank_percent', 'ORP', '#f5a623') : nothing}
          ${show.meter ? this.meter(742) : nothing}
          ${show.filling ? this.valve(742) : nothing}
          ${show.filtration ? svg`<g transform="translate(0 80)">${this.pumpScreen(PUMP_X, this.entity('filtration'), rpm === undefined || flowText === undefined ? undefined : `${Math.round(rpm)} ${speedUnit(this.hass?.states[deviceMetricId(instance, 0, 1)])}`, rpm === undefined ? undefined : flowText)}</g>` : nothing}
          ${show.heater ? svg`<g transform=${`translate(${MODE_X} 205) scale(1.2) translate(${-MODE_X} -196)`}>${this.modePlate(MODE_X, mode === 'MODE' ? '—' : mode, entityFor(instance, 'select', 'pl_operating_mode'))}</g>` : nothing}
          </g>
          ${show.air ? this.airChip() : nothing}
        </svg>
        ${show.filtration ? this.machine('pump', PUMP_X, 150, filtrationOn, 'Pompe de filtration') : nothing}
        ${show.heater ? this.machine('heatpump', PAC_X, 130, heaterOn, 'Pompe à chaleur', this.entity('heater'), setpoint === undefined ? '—' : `${setpoint}°`, setpointId) : nothing}
      </div>
      ${buttons.length ? html`<div class=actions>${buttons.map(button => this.button(button))}</div>` : nothing}
    </div></ha-card>`;
  }

  static styles = css`
    :host{display:block;container-type:inline-size;color:var(--primary-text-color);font-family:var(--ha-font-family-body,inherit)}
    ha-card{overflow:hidden}
    .body{padding:10px 12px 12px;display:flex;flex-direction:column;gap:10px}
    .scene{position:relative;width:100%;aspect-ratio:800/450}
    svg{display:block;width:100%;height:100%;overflow:visible}
    text{fill:currentColor;font-family:inherit}
    [role=button]{cursor:pointer;outline:none}
    [role=button]:focus-visible{outline:2px solid var(--primary-color);outline-offset:2px}
    .pool-rim{fill:#2c4a69;stroke:#8fa6bf;stroke-width:8}
    .pool-tiles{fill:none;stroke:rgba(20,40,70,.55);stroke-width:7.5;stroke-dasharray:2 22}
    .pool-wave{fill:none;stroke:rgba(255,255,255,.5);stroke-width:3;stroke-linecap:round}
    .pool-temp{font-size:40px;font-weight:700;fill:#fff;paint-order:stroke;stroke:rgba(5,40,80,.45);stroke-width:4px}
    .thermo rect,.thermo circle{fill:#ff6b5e;stroke:#fff;stroke-width:3.5}
    .gauge-rim{fill:#8da4bd;stroke:#dbe7f3;stroke-width:1.5}
    .gauge-gloss{fill:none;stroke:rgba(255,255,255,.28);stroke-width:5;stroke-linecap:round}
    .gauge-plate{fill:rgba(6,28,56,.96);stroke:#2b4b6e;stroke-width:2}
    .gauge-track{fill:none;stroke:rgba(255,255,255,.16);stroke-width:9;stroke-linecap:butt}
    .band{fill:none;stroke-width:9}
    .band-good{stroke:#22c55e}.band-medium{stroke:#fb923c}.band-bad{stroke:#ef4444}.band-watch{stroke:#facc15}.band-outside{stroke:#94a3b8}
    .gauge-marker{fill:#fff;stroke:#0a3055;stroke-width:2}
    .gauge-value{font-size:27px;font-weight:700;fill:#fff}
    .gauge-unit{font-size:11px;fill:rgba(255,255,255,.75)}
    .gauge-label{font-size:15px;font-weight:600;fill:rgba(255,255,255,.9)}
    .tube path{fill:none;stroke-linecap:round;stroke-linejoin:round}
    .tube-shell{stroke:#14202f;stroke-width:24}
    .tube-wall{stroke:#6f86a1;stroke-width:21}
    .tube-glass{stroke:#b8cde2;stroke-width:15;opacity:.9}
    .tube-core{stroke:#0e2540;stroke-width:9;opacity:.85}
    .pipe-flow{fill:none;stroke:#7fe0ff;stroke-width:4;stroke-linecap:round;stroke-dasharray:14 18;opacity:0}
    .pipe-flow[data-running=true]{opacity:.9;animation:flow 1s linear infinite}
    @keyframes flow{to{stroke-dashoffset:-32}}
    .doser-body{fill:#1d3550;stroke:var(--dose);stroke-width:3}
    .doser-head{fill:rgba(190,225,255,.16);stroke:#b8cde2;stroke-width:2}
    .doser-gloss{fill:none;stroke:rgba(255,255,255,.7);stroke-width:2;stroke-linecap:round}
    .rotor-arm{stroke:#9fb2c7;stroke-width:2;fill:none}
    .roller{fill:var(--dose)}
    .rotor-hub{fill:#dbe6f2}
    .rotor-spin{transform-origin:0 0}
    .doser[data-running=true] .rotor-spin{animation:flowio-rotor 1.4s linear infinite}
    @keyframes flowio-rotor{to{transform:rotate(360deg)}}
    .drop{fill:var(--dose);animation:flowio-drop 1.1s linear infinite}
    @keyframes flowio-drop{0%{transform:translateY(0);opacity:1}100%{transform:translateY(44px);opacity:.2}}
    .cap{fill:var(--dose);stroke:rgba(0,0,0,.3);stroke-width:1.5}
    .shadow{fill:rgba(0,0,0,.35)}
    .tank{fill:rgba(255,255,255,.07)}
    .tank-outline{fill:none;stroke:rgba(255,255,255,.65);stroke-width:2.5;stroke-linejoin:round}
    .liquid{fill:var(--dose);opacity:.85;animation:flowio-wave 3s ease-in-out infinite alternate}
    @keyframes flowio-wave{to{transform:translateX(-11px)}}
    .doser[data-low=true] .liquid{fill:#ef4444}
    .doser[data-low=true] .tank-text{animation:flowio-blink 1s ease-in-out infinite}
    @keyframes flowio-blink{50%{opacity:.35}}
    .glass{fill:#fff;opacity:.2}
    .tick{stroke:rgba(255,255,255,.75);stroke-width:1.6}
    .float{transform-origin:0 8px;animation:flowio-bob 2.8s ease-in-out infinite alternate}
    @keyframes flowio-bob{from{transform:translateY(-2px) rotate(-3.5deg)}to{transform:translateY(3px) rotate(3.5deg)}}
    .ripple{fill:none;stroke:rgba(255,255,255,.55);stroke-width:1.6}
    .duck-body,.duck-head,.duck-tail{fill:url(#duck-grad);stroke:#d99a00;stroke-width:1.2}
    .duck-beak-line{fill:none;stroke:#a8480a;stroke-width:.7}
    .duck-shine{fill:#fff;opacity:.55}
    .duck-shine-2{fill:#fff;opacity:.35}
    .duck-wing{fill:#f7b500;stroke:#d99a00;stroke-width:.8}
    .duck-beak{fill:url(#beak-grad);stroke:#c4570a;stroke-width:.9}
    .ring-out{fill:url(#ring-grad);stroke:#d94c86;stroke-width:1.4}
    .ring-in{fill:#157bc0;stroke:#e05f93;stroke-width:1.2}
    .ring-light{fill:none;stroke:rgba(255,255,255,.75);stroke-width:2.2;stroke-linecap:round}
    .ring-seam{fill:none;stroke:rgba(190,50,110,.5);stroke-width:1.1;stroke-linecap:round}
    .fl-neck-out{fill:none;stroke:#e0558f;stroke-width:9;stroke-linecap:round}
    .fl-neck-in{fill:none;stroke:#ff8fbc;stroke-width:5.4;stroke-linecap:round}
    .fl-tail{fill:#ff8fbc;stroke:#e0558f;stroke-width:1}
    .fl-tail-2{fill:none;stroke:#e0558f;stroke-width:1}
    .fl-head{fill:#ff8fbc;stroke:#e0558f;stroke-width:1.2}
    .fl-beak{fill:#ffc9dc;stroke:#e0558f;stroke-width:.8}
    .fl-beak-tip{fill:#2b2230}
    .eye-shine{fill:#fff}
    .eye{fill:#14202f;transform-box:fill-box;transform-origin:center;animation:flowio-eye 3.4s infinite}
    @keyframes flowio-eye{0%,88%,100%{transform:scaleY(1)}92%,95%{transform:scaleY(.05)}}
    .doser-label{font-size:15px;font-weight:700;fill:rgba(255,255,255,.92)}
    .power-disc{fill:#16283d;stroke:#8fa3ba;stroke-width:2}
    .power-icon{fill:none;stroke:#cbd5e1;stroke-width:2;stroke-linecap:round}
    .power[data-state=on] .power-disc{fill:#0f5132;stroke:#34d399}
    .power[data-state=on] .power-icon{stroke:#7dffc0}
    .screen-box{fill:#06121f;stroke:rgba(143,163,186,.8);stroke-width:2}
    .mode-frame{fill:#06121f;stroke:rgba(143,163,186,.85);stroke-width:2.5}
    .mode-label-bg{fill:#2b3440}
    .mode-label{font-size:10.5px;font-weight:700;fill:#d5dde8}
    .mode-value{font-size:14px;font-weight:800;fill:#f5a623;letter-spacing:.5px}
    .mode-dot{fill:#f5a623}
    .machine-screen{position:absolute;left:73%;top:19%;width:21%;height:26%;display:flex;align-items:center;justify-content:center;padding:0;border:0;background:transparent;color:#8fe6ff;font-family:inherit;font-weight:700;font-size:max(9px,1.85cqw);line-height:1;cursor:pointer;pointer-events:auto;text-shadow:0 0 6px rgba(120,220,255,.6)}
    .screen-left{font-size:12px;font-weight:700;fill:#f5a623;letter-spacing:.5px}
    .screen-right{font-size:14px;font-weight:700;fill:#e8f6ff}
    .air-box{fill:rgba(6,28,56,.85);stroke:rgba(110,200,255,.7);stroke-width:2}
    .air-label{font-size:13px;font-weight:600;fill:rgba(255,255,255,.75)}
    .air-value{font-size:20px;font-weight:700;fill:#fff}
    .valve-body{fill:#1d3550;stroke:#cbd5e1;stroke-width:3;stroke-linejoin:round}
    .valve-stem{stroke:#cbd5e1;stroke-width:3}
    .valve-handle{fill:#ef4444}
    .valve[data-state=open] .valve-handle{fill:#34d399}
    .valve[data-state=open] .valve-body{fill:#0f5132}
    .valve-label{font-size:12px;font-weight:600;fill:rgba(255,255,255,.88);paint-order:stroke;stroke:rgba(5,25,50,.8);stroke-width:3px}
    .hose{fill:none;stroke:var(--dose);stroke-width:4;stroke-linecap:round;opacity:.85}
    .doser-label{font-size:15px;font-weight:700;fill:var(--dose)}
    .tank-name{font-size:14px;font-weight:700;fill:#fff;paint-order:stroke;stroke:rgba(5,25,50,.7);stroke-width:3px}
    .tank-text{font-size:21px;font-weight:700;fill:#fff;paint-order:stroke;stroke:rgba(5,25,50,.7);stroke-width:3px}
    .pill-box{fill:rgba(255,255,255,.08);stroke:rgba(255,255,255,.4);stroke-width:2.5}
    .pill[data-state=on] .pill-box{stroke:#34d399}
    .led{fill:#6b7280}
    .pill[data-state=on] .led{fill:#34d399;filter:drop-shadow(0 0 5px #34d399)}
    .pill-label{font-size:19px;font-weight:700}
    .pill-state{font-size:19px;font-weight:700;fill:rgba(255,255,255,.85)}
    .pill[data-state=on] .pill-state{fill:#34d399}
    .meter-body{fill:#1d3550;stroke:rgba(255,255,255,.55);stroke-width:3}
    .meter-title{font-size:12px;font-weight:700;fill:rgba(255,255,255,.9)}
    .meter-window{fill:#fff;stroke:rgba(255,255,255,.4)}
    .meter-digits{font-size:14.5px;font-weight:700;font-family:ui-monospace,monospace;fill:#111827}
    .meter-red{fill:#dc2626}
    .meter-flow{font-size:13px;font-weight:600;fill:rgba(255,255,255,.88)}
    .machine-slot{position:absolute;pointer-events:none}
    .machine-slot::after{content:'';position:absolute;left:8%;right:8%;bottom:-3%;height:10%;border-radius:50%;background:radial-gradient(ellipse at center,rgba(0,0,0,.45),transparent 70%);z-index:-1}
    .machine{max-width:none}
    .hotspot{position:absolute;left:71.5%;top:55%;width:24%;aspect-ratio:1;padding:0;border:2px solid transparent;border-radius:50%;background:transparent;cursor:pointer;pointer-events:auto}
    .hotspot[data-state=on]{border-color:#34d399;box-shadow:0 0 8px #34d399}
    .hotspot:focus-visible{outline:2px solid var(--primary-color)}
        .actions{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(110px,100%),1fr));gap:clamp(8px,1.2cqw,20px)}
        .action{display:flex;align-items:center;justify-content:center;gap:.5em;padding:.75em .6em;border:1px solid var(--divider-color);border-radius:1em;background:rgba(255,255,255,.06);color:inherit;font:inherit;font-size:clamp(14px,2.1cqw,44px);font-weight:600;text-decoration:none;cursor:pointer}
    .action ha-icon{--mdc-icon-size:1.6em;color:var(--primary-color)}
    [data-pending=true]{animation:flowio-pending .8s ease-in-out infinite}
    @keyframes flowio-pending{50%{opacity:.45}}
    .action[data-on=true]{border-color:#facc15;background:rgba(250,204,21,.14)}
    .action[data-on=true] ha-icon{color:#facc15}
    .action[data-tone=ok] ha-icon{color:#34d399}.action[data-tone=alert]{border-color:#ef4444;background:rgba(239,68,68,.16)}.action[data-tone=alert] ha-icon{color:#ef4444}
    .action:disabled,.action[aria-disabled=true]{opacity:.5;cursor:default}
    @container(max-width:560px){.actions{grid-template-columns:repeat(2,1fr)}}
    @media(prefers-reduced-motion:reduce){.pipe-flow,.rotor-spin,.liquid,.float,.eye,.drop,[data-pending=true]{animation:none!important}}
  `;
}

class FlowioSynopticCardEditor extends LitElement {
  readonly instanceList = new EditorInstances(this, () => this.hass, () => this.config);
  static properties = { hass: { attribute: false }, config: { state: true }, error: { state: true } };
  declare hass?: Hass;
  private config?: SynopticConfig;
  private error = '';

  setConfig(input: unknown) { this.config = normalizeSynopticConfig(input); this.error = ''; }

  private changed(event: CustomEvent) {
    event.stopPropagation();
    try {
      const config = normalizeSynopticConfig({ ...(event.detail?.value ?? {}) });
      this.config = config; this.error = '';
      this.dispatchEvent(new CustomEvent('config-changed', { detail: { config: serializeSynopticConfig(config) }, bubbles: true, composed: true }));
    } catch (error) {
      this.error = error instanceof Error ? error.message : 'Configuration invalide';
    }
  }

  render() {
    if (!this.config || !this.hass) return nothing;
    const schema = [controllerField(this.instanceList.list), designField, { name: 'meter_input', selector: { number: { min: 0, max: 15, mode: 'box' } } }, { name: 'flow_input', selector: { number: { min: 0, max: 15, mode: 'box' } } }, { name: 'flow_entity', selector: { entity: { domain: 'sensor' } } }, ...ACCESSORIES.map(accessory => ({ name: showKey(accessory.key), selector: { boolean: {} } }))];
    const labels: Record<string, string> = { controller: 'Instance Flow.io', design: 'Design', meter_input: 'Entrée numérique du compteur d’eau (0 à 15)', flow_input: 'Entrée numérique du débitmètre (0 à 15)', flow_entity: 'Capteur de débit (optionnel, remplace celui de l’entrée)', ...Object.fromEntries(ACCESSORIES.map(accessory => [showKey(accessory.key), accessory.label])) };
    const data = { controller: this.config.controller ?? '', meter_input: this.config.meter_input, flow_input: this.config.flow_input, flow_entity: this.config.flow_entity ?? '', ...Object.fromEntries(ACCESSORIES.map(accessory => [showKey(accessory.key), this.config!.show[accessory.key]])), design: (this.config as { design?: string }).design };
    return html`${this.error ? html`<p role=alert>${this.error}</p>` : nothing}<p>Schéma de la piscine : choisir les accessoires à afficher. Les valeurs viennent des entités de l’instance Flow.io ; un accessoire dont l’entité est absente reste grisé.</p>
      <ha-form .hass=${this.hass} .data=${data} .schema=${schema} .computeLabel=${(item: { name: string }) => labels[item.name] ?? item.name} @value-changed=${this.changed}></ha-form>`;
  }

  static styles = css`:host{display:block}p[role=alert]{color:var(--error-color)}p{color:var(--secondary-text-color)}`;
}

if (!customElements.get('flowio-synoptic-card')) customElements.define('flowio-synoptic-card', FlowioSynopticCard);
if (!customElements.get('flowio-synoptic-card-editor')) customElements.define('flowio-synoptic-card-editor', FlowioSynopticCardEditor);
