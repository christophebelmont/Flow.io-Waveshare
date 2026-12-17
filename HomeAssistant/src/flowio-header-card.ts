import { designClass } from './design';
import { EditorInstances, controllerField } from './instance';
import { InstanceController } from './instance';
import { LitElement, html, svg, css, nothing } from 'lit';
import './order-list';
import { mergeOrder } from './order-list';
import { entityId, MEASUREMENTS, type Measurement } from './entities';
import { available, type Hass } from './model';
import { userScale, gaugeGeometry, numericValue } from './gauge-model';
import { qualityFor, pressureQuality, bandPath, arcMarker } from './gauge-quality';
import { iconFor, toneFor } from './visual';
import {
  gaugeLabel,
  gaugeUnit,
  normalizeHeaderConfig,
  poolStatus,
  statusDescription,
  type HeaderConfig
} from './header-model';

const RADIUS = 46, CIRCUMFERENCE = 2 * Math.PI * RADIUS, ARC_LENGTH = CIRCUMFERENCE / 2, START = 180, SPAN = 180;
const STATUS_ICONS = {
  ok: 'mdi:check-circle-outline',
  alert: 'mdi:alert-circle-outline',
  unknown: 'mdi:help-circle-outline'
} as const;

class FlowioHeaderCard extends LitElement {
  readonly instanceResolver = new InstanceController(this, () => this.hass, () => this.config);
  static properties = { hass: { attribute: false }, config: { state: true } };
  declare hass?: Hass;
  private config?: HeaderConfig;

  static getConfigElement() { return document.createElement('flowio-header-card-editor'); }
  static getStubConfig(): HeaderConfig { return normalizeHeaderConfig({}); }
  setConfig(input: unknown) { this.config = normalizeHeaderConfig(input); }
  getCardSize() { return 2; }

  private more(role: Measurement) {
    if (!this.config || !this.hass) return;
    const id = entityId(this.config.instance, role);
    if (this.hass.states[id]) {
      this.dispatchEvent(new CustomEvent('hass-more-info', { detail: { entityId: id }, bubbles: true, composed: true }));
    }
  }

  private bar(role: Measurement, d: { state: { state: string } | undefined; scale: { min: number; max: number } | undefined; value: number | undefined; unit: string; label: string; text: string; quality: ReturnType<typeof qualityFor>; userColor: string | undefined }) {
    const { scale, value, quality } = d;
    const pct = (v: number) => scale ? Math.min(100, Math.max(0, (v - scale.min) / (scale.max - scale.min) * 100)) : 0;
    const fmt = (v: number) => String(Math.round(v * 100) / 100).replace('.', ',');
    return html`<button type=button class="gauge bar" data-role=${role} data-tone=${toneFor(role)} style=${d.userColor ? `--flowio-accent:${d.userColor}` : nothing} data-quality=${quality?.tone ?? nothing} ?disabled=${!d.state} @click=${() => this.more(role)}>
      <span class=bar-head><span class=bar-label><ha-icon .icon=${iconFor(role)} aria-hidden=true></ha-icon>${d.label}</span><strong>${d.text}${d.unit ? html` <small>${d.unit}</small>` : nothing}</strong></span>
      <span class=bar-track>
        ${value !== undefined && scale ? html`<i class=${`fill${quality ? ` band-${quality.tone}` : ''}`} style=${`width:${pct(value)}%`}></i>` : nothing}
      </span>
      ${scale ? html`<span class=bar-scale><span>${fmt(scale.min)}</span><span>${fmt(scale.max)}</span></span>` : nothing}
    </button>`;
  }

  private ring(role: Measurement) {
    const config = this.config!, state = this.hass!.states[entityId(config.instance, role)];
    const scale = userScale(role, config.scales?.[role], state?.attributes);
    const value = numericValue(available(state) ? state.state : undefined);
    const unit = gaugeUnit(role, state?.attributes.unit_of_measurement);
    const label = gaugeLabel(role);
    const text = value === undefined ? '—' : state!.state;
    const geometry = scale ? gaugeGeometry(value, scale.min, scale.max) : undefined;
    const custom = role === 'water_temperature' || role === 'air_temperature' ? config.colors?.[role] : undefined;
    const userColor = custom ? (custom.startsWith('#') ? custom : `var(--${custom}-color)`) : undefined;
    const quality0 = scale && value !== undefined
      ? (role === 'ph' || role === 'orp' ? qualityFor(role, value, scale.min, scale.max) : role === 'pressure' && unit === 'bar' ? pressureQuality(value, scale.min, scale.max) : undefined)
      : undefined;
    if (config.gauge_style === 'bar') return this.bar(role, { state, scale, value, unit, label, text, quality: quality0, userColor });
    const tq = config.gauge_style === 'three_quarter', valueOnly = config.gauge_style === 'value';
    const arcLength = tq ? CIRCUMFERENCE * 0.75 : ARC_LENGTH, start = tq ? 135 : START, span = tq ? 270 : SPAN;
    const arc = `${arcLength} ${CIRCUMFERENCE}`;
    const rotate = `rotate(${start} 60 60)`;
    const quality = quality0;
    const marker = quality && scale ? arcMarker(value!, scale.min, scale.max, RADIUS, start, span) : undefined;
    return html`<button type=button class=gauge style=${userColor ? `--flowio-accent:${userColor}` : nothing} data-role=${role} data-tone=${toneFor(role)} data-quality=${quality?.tone ?? nothing} ?disabled=${!state} @click=${() => this.more(role)}>
      ${valueOnly ? html`<span class=reading-only><strong>${text}</strong>${unit ? html`<small>${unit}</small>` : nothing}</span>` : html`<span class=${tq ? 'dial tq' : 'dial'}>
        <svg viewBox=${tq ? '2 4 116 96' : '2 4 116 68'} role=img aria-label=${`${label} : ${text}${unit ? ` ${unit}` : ''}`}>
          <circle class=track cx=60 cy=60 r=46 fill=none stroke-width=8 stroke-linecap=round stroke-dasharray=${arc} transform=${rotate}></circle>
          ${quality && scale ? quality.bands.map(b => svg`<path class=${`band-${b.tone}`} d=${bandPath(b.from, b.to, scale.min, scale.max, RADIUS, start, span)} fill=none stroke-width=8></path>`)
            : geometry && geometry.ratio > 0 ? svg`<circle class=progress cx=60 cy=60 r=46 fill=none stroke-width=8 stroke-linecap=round stroke-dasharray=${`${arcLength * geometry.ratio} ${CIRCUMFERENCE}`} transform=${rotate}></circle>` : nothing}
          ${marker ? svg`<circle class=marker cx=${marker.x} cy=${marker.y} r=6 stroke-width=2.5></circle>` : nothing}
        </svg>
        <span class=reading><strong>${text}</strong>${unit ? html`<small>${unit}</small>` : nothing}</span>
      </span>`}
      <span class=caption><ha-icon .icon=${iconFor(role)} aria-hidden=true></ha-icon>${label}</span>
    </button>`;
  }

  render() {
    const config = this.config, hass = this.hass;
    if (!config || !hass) return html`<ha-card><div class=body>En attente de Home Assistant…</div></ha-card>`;
    const status = poolStatus(hass, config.instance);
    const description = statusDescription(hass, config.instance);
    return html`<ha-card class=${designClass(config)}>
      <div class=body>
        ${config.status ? html`<div class=status data-tone=${status.tone}>
          <span class=eyebrow>${config.title}</span>
          <div class=status-line>
            <ha-icon class=status-icon .icon=${STATUS_ICONS[status.tone]} aria-hidden=true></ha-icon>
            <span class=status-title>${status.label}</span>
          </div>
          ${description ? html`<p class=status-description>${description}</p>` : nothing}
        </div>` : nothing}
        <div class=gauges>${config.measurements.map(role => this.ring(role))}</div>
      </div>
    </ha-card>`;
  }

  static styles = css`
    :host{display:block;container-type:inline-size;color:var(--primary-text-color);font-family:var(--ha-font-family-body,inherit);--flowio-water:var(--flowio-water-color,var(--blue-color,var(--primary-color)));--flowio-air:var(--flowio-air-color,var(--amber-color,var(--accent-color,var(--primary-color))));--flowio-ph:var(--flowio-ph-color,var(--purple-color,var(--accent-color,var(--primary-color))));--flowio-orp:var(--flowio-orp-color,var(--cyan-color,var(--info-color,var(--primary-color))));--flowio-pressure:var(--flowio-pressure-color,var(--orange-color,var(--accent-color,var(--primary-color))))}
    ha-card{position:relative;overflow:hidden}
    .body{display:flex;flex-wrap:wrap;align-items:center;gap:16px 24px;padding:30px 16px}
    .status{flex:1 1 240px;min-width:0}
    .eyebrow{display:block;font-size:calc(.68rem * var(--flowio-font-scale, 1.32));font-weight:600;letter-spacing:.14em;text-transform:uppercase;color:var(--secondary-text-color)}
    .status-line{display:flex;align-items:center;gap:10px;margin-top:6px}
    .status-icon{flex-shrink:0;--mdc-icon-size:26px;color:var(--secondary-text-color)}
    .status[data-tone=ok] .status-icon{color:var(--success-color,#2e7d32)}
    .status[data-tone=alert] .status-icon{color:var(--error-color)}
    .status-title{font-size:calc(1.35rem * var(--flowio-font-scale, 1.32));font-weight:600;line-height:1.2;overflow-wrap:anywhere}
    .status-description{margin:6px 0 0;font-size:calc(.82rem * var(--flowio-font-scale, 1.32));line-height:1.45;color:var(--secondary-text-color)}
    .gauges{display:flex;flex-wrap:wrap;justify-content:flex-end;gap:8px 18px;margin-inline-start:auto}
    .gauge.bar{width:100%;min-width:150px;flex:1 1 150px;align-items:stretch;gap:5px;text-align:start}
    .bar-head{display:flex;justify-content:space-between;align-items:baseline;gap:8px;font-size:calc(.78rem * var(--flowio-font-scale, 1.32))}
    .bar-label{display:flex;align-items:center;gap:4px;font-weight:600}.bar-label ha-icon{--mdc-icon-size:15px;color:var(--flowio-accent)}
    .bar-head small{font-weight:400;opacity:.8}
    .bar-track{position:relative;display:block;height:10px;border-radius:5px;background:var(--divider-color);overflow:visible}
    .bar-track i{position:absolute;top:0;bottom:0;display:block;background:var(--flowio-accent)}
    .bar-track i.fill{left:0;border-radius:5px}
    .bar-track i.band-good{background:#22c55e}.bar-track i.band-watch{background:#facc15}.bar-track i.band-medium{background:#fb923c}.bar-track i.band-bad{background:#ef4444}
    .bar-marker{position:absolute;top:50%;width:12px;height:12px;margin:-6px 0 0 -6px;border-radius:50%;background:#fff;border:2.5px solid #0a3055;box-sizing:border-box}
    .bar-scale{display:flex;justify-content:space-between;font-size:calc(.64rem * var(--flowio-font-scale, 1.32));color:var(--secondary-text-color)}
    ha-card.flowio .bar-scale{color:rgba(255,255,255,.7)}ha-card.flowio .bar-track{background:rgba(255,255,255,.16)}
    .gauge{display:flex;flex-direction:column;align-items:center;gap:4px;width:120px;padding:0;border:0;background:none;color:inherit;font:inherit;cursor:pointer;touch-action:manipulation;-webkit-tap-highlight-color:transparent}
    .gauge:disabled{cursor:default}
    .dial{position:relative;width:120px;height:70px}
    .dial.tq{height:100px}.dial.tq .reading{justify-content:center;padding-bottom:0}
    .reading-only{display:flex;align-items:baseline;justify-content:center;gap:3px;min-height:36px}
    .reading-only strong{font-size:calc(1.5rem * var(--flowio-font-scale, 1.32));font-weight:600;line-height:1;font-variant-numeric:tabular-nums;letter-spacing:-.03em;color:var(--flowio-accent,inherit)}
    .reading-only small{font-size:calc(.7rem * var(--flowio-font-scale, 1.32));color:var(--secondary-text-color)}
    ha-card.flowio .reading-only strong{color:#fff}ha-card.flowio .reading-only small{color:rgba(255,255,255,.75)}
    .dial svg{display:block;width:100%;height:100%}
    .track{stroke:var(--divider-color);opacity:.6}
    .progress{stroke:var(--flowio-accent);transition:stroke-dasharray .24s ease}
    .band-good{stroke:#22c55e}.band-medium{stroke:#fb923c}.band-bad{stroke:#ef4444}.band-watch{stroke:#facc15}
    .marker{fill:#fff;stroke:#0a3055}
    .reading{position:absolute;inset:0;display:flex;flex-direction:column;align-items:center;justify-content:flex-end;padding-bottom:2px;pointer-events:none}
    .reading strong{font-size:calc(1.2rem * var(--flowio-font-scale, 1.32));font-weight:600;line-height:1;font-variant-numeric:tabular-nums;letter-spacing:-.03em}
    .reading small{font-size:calc(.66rem * var(--flowio-font-scale, 1.32));color:var(--secondary-text-color)}
    .caption{display:flex;align-items:center;gap:4px;font-size:calc(.72rem * var(--flowio-font-scale, 1.32));color:var(--secondary-text-color)}
    .caption ha-icon{--mdc-icon-size:15px;color:var(--flowio-accent)}
    .gauge[data-tone=water]{--flowio-accent:var(--flowio-water)}
    .gauge[data-tone=air]{--flowio-accent:var(--flowio-air)}
    .gauge[data-tone=ph]{--flowio-accent:var(--flowio-ph)}
    .gauge[data-tone=orp]{--flowio-accent:var(--flowio-orp)}
    .gauge[data-tone=pressure]{--flowio-accent:var(--flowio-pressure)}
    ha-card.flowio{background:linear-gradient(120deg,#0b3f6b,#0a3055 55%,#082a49);border:0;color:#fff}
    ha-card.flowio .eyebrow{color:#8fd3f4}
    ha-card.flowio .status-icon{color:#5fd0e0}
    ha-card.flowio .status[data-tone=ok] .status-icon{color:#5fd0e0}
    ha-card.flowio .status[data-tone=alert] .status-icon{color:#ffb4ab}
    ha-card.flowio .status-title{color:#fff}
    ha-card.flowio .status-description{color:rgba(255,255,255,.82)}
    ha-card.flowio .track{stroke:rgba(255,255,255,.16);opacity:1}
    ha-card.flowio .reading strong{color:#fff}
    ha-card.flowio .reading small{color:rgba(255,255,255,.75)}
    ha-card.flowio .caption{color:rgba(255,255,255,.88);text-transform:uppercase;letter-spacing:.08em;font-weight:600}
    ha-card.flowio .gauge[data-tone=water]{--flowio-accent:#38d0e8}
    ha-card.flowio .gauge[data-tone=orp]{--flowio-accent:#34d399}
    ha-card.flowio .gauge[data-tone=air]{--flowio-accent:#fbbf24}
    ha-card.flowio .gauge[data-tone=ph]{--flowio-accent:#c084fc}
    ha-card.flowio .gauge[data-tone=pressure]{--flowio-accent:#fb923c}
    @container(max-width:620px){.body{justify-content:center}.status{flex-basis:100%}.gauges{width:100%;justify-content:center;margin-inline-start:0}}
    @media (prefers-reduced-motion: reduce){.progress{transition:none}}
  `;
}

class FlowioHeaderCardEditor extends LitElement {
  readonly instanceList = new EditorInstances(this, () => this.hass, () => this.config);

  static properties = { hass: { attribute: false }, config: { state: true }, error: { state: true } };
  declare hass?: Hass;
  private config?: HeaderConfig;
  private error = '';

  setConfig(input: unknown) { this.config = normalizeHeaderConfig(input); this.error = ''; }

  private commit(config: HeaderConfig) {
    this.config = config;
    this.error = '';
    this.dispatchEvent(new CustomEvent('config-changed', { detail: { config }, bubbles: true, composed: true }));
  }

  private changed(event: CustomEvent) {
    event.stopPropagation();
    if (!this.config) return;
    try {
      const value = (event.detail?.value ?? {}) as Record<string, unknown>;
      value.scales = this.customScales(value.scales as HeaderConfig['scales']);
      const selected = Array.isArray(value.measurements) ? value.measurements as Measurement[] : this.config.measurements;
      this.commit(normalizeHeaderConfig({ ...value, measurements: mergeOrder(this.config.measurements, selected) }));
    } catch (error) {
      this.error = error instanceof Error ? error.message : 'Configuration invalide';
    }
  }

  /** Échelle par défaut d'une jauge : attributs de l'entité, sinon firmware. */
  private defaultScale(role: Measurement) {
    return userScale(role, undefined, this.hass?.states[entityId(this.config!.instance, role)]?.attributes);
  }

  /** Minimum/maximum affichés dans l'éditeur : valeur saisie, sinon valeur par défaut. */
  private shownScales(): Record<string, { min: number; max: number }> {
    return Object.fromEntries(this.config!.measurements.map(role => {
      const base = this.defaultScale(role), own = this.config!.scales?.[role];
      return [role, { min: own?.min ?? base.min, max: own?.max ?? base.max }];
    }));
  }

  /** On n'enregistre que les bornes différentes de la valeur par défaut. */
  private customScales(scales: HeaderConfig['scales']): HeaderConfig['scales'] {
    const result: NonNullable<HeaderConfig['scales']> = {};
    for (const role of this.config!.measurements) {
      const base = this.defaultScale(role), entry = scales?.[role], custom: { min?: number; max?: number } = {};
      if (typeof entry?.min === 'number' && entry.min !== base.min) custom.min = entry.min;
      if (typeof entry?.max === 'number' && entry.max !== base.max) custom.max = entry.max;
      if (custom.min !== undefined || custom.max !== undefined) result[role] = custom;
    }
    return result;
  }

  private reorder(order: string[]) {
    if (!this.config) return;
    try {
      this.commit(normalizeHeaderConfig({ ...this.config, measurements: order }));
    } catch (error) {
      this.error = error instanceof Error ? error.message : 'Configuration invalide';
    }
  }

  render() {
    if (!this.config || !this.hass) return nothing;
    const schema = [
      { name: 'title', selector: { text: {} } },
      controllerField(this.instanceList.list),
      { name: 'design', selector: { select: { mode: 'dropdown', options: [{ value: 'standard', label: 'Standard' }, { value: 'flowio', label: 'Flow.io' }] } } },
      { name: 'gauge_style', selector: { select: { mode: 'dropdown', options: [{ value: 'arc', label: 'Demi-cercle' }, { value: 'three_quarter', label: '3/4 de cercle' }, { value: 'bar', label: 'Barre' }, { value: 'value', label: 'Valeurs seules' }] } } },
      { name: 'status', selector: { boolean: {} } }
    ];
    const measurementSchema = [
      { name: 'measurements', selector: { select: { multiple: true, mode: 'list', options: MEASUREMENTS.map(value => ({ value, label: gaugeLabel(value) })) } } },
      { name: 'scales', type: 'expandable', schema: this.config.measurements.map(role => ({ name: role, type: 'expandable', schema: [
        { name: 'min', selector: { number: { mode: 'box', step: 0.01 } } },
        { name: 'max', selector: { number: { mode: 'box', step: 0.01 } } }
      ] })) },
      { name: 'colors', type: 'expandable', schema: this.config.measurements.filter(role => role === 'water_temperature' || role === 'air_temperature').map(role => (
        { name: role, selector: { ui_color: { include_state: false, include_none: false } } })) }
    ];
    const labels: Record<string, string> = {
      title: 'Libellé',
      controller: 'Instance Flow.io',
      design: 'Design',
      gauge_style: 'Forme des jauges',
      status: 'Afficher l’état du bassin',
      measurements: 'Jauges affichées',
      scales: 'Échelles des jauges (vide = valeur de l’entité ou du firmware)',
      colors: 'Couleurs des températures (vide = couleur par défaut)',
      min: 'Minimum',
      max: 'Maximum',
      water_temperature: 'Eau', air_temperature: 'Air', ph: 'pH', orp: 'ORP', pressure: 'Pression'
    };
    const computeLabel = (field: { name: string }) => labels[field.name] ?? field.name;
    const items = this.config.measurements.map(role => ({ value: role, label: gaugeLabel(role) }));
    return html`${this.error ? html`<p role=alert>${this.error}</p>` : nothing}<ha-form .hass=${this.hass} .data=${this.config} .schema=${schema} .computeLabel=${computeLabel} @value-changed=${this.changed}></ha-form><flowio-order-list .items=${items} @order-changed=${(event: CustomEvent) => this.reorder(event.detail.order)}></flowio-order-list><ha-form .hass=${this.hass} .data=${{ ...this.config, scales: this.shownScales() }} .schema=${measurementSchema} .computeLabel=${computeLabel} @value-changed=${this.changed}></ha-form>`;
  }

  static styles = css`:host{display:block}p[role=alert]{color:var(--error-color)}`;
}

if (!customElements.get('flowio-header-card')) customElements.define('flowio-header-card', FlowioHeaderCard);
if (!customElements.get('flowio-header-card-editor')) customElements.define('flowio-header-card-editor', FlowioHeaderCardEditor);
