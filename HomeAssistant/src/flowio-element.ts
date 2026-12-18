import { LitElement, html, svg, css, nothing, type TemplateResult } from 'lit';
import { live } from 'lit/directives/live.js';
import { designClass } from './design';
import { InstanceController } from './instance';
import { entityId, meterEntity, type Measurement } from './entities';
import { available, type Hass } from './model';
import { attributeScale, gaugeGeometry, numericValue, userScale } from './gauge-model';
import { qualityFor, pressureQuality, bandPath, arcMarker } from './gauge-quality';
import { iconFor, toneFor } from './visual';
import { gaugeLabel, gaugeUnit } from './header-model';
import type { ElementKind } from './unified-model';
import { LOGO_FLOWIO_BANNER_DARK, LOGO_FLOWIO_BANNER_LIGHT } from './logo-art';

export interface ElementConfig {
  kind: ElementKind;
  display: string;
  role?: Measurement;
  entity?: string;
  name?: string;
  icon?: string;
  design?: string;
  controller?: string;
  /** Instance résolue par le registre HA (interne). */
  instance: string;
}

const RADIUS = 46, CIRCUMFERENCE = 2 * Math.PI * RADIUS;

/**
 * Un seul élément Flow.io : une mesure métier, une entrée analogique, une sortie (interrupteur) ou une entrée numérique,
 * avec le mode d'affichage choisi (jauge en demi-cercle, 3/4 de cercle, barre, valeur ; interrupteur, case à cocher, bouton, tuile, pastille).
 */
export class FlowioElement extends LitElement {
  readonly instanceResolver = new InstanceController(this, () => this.hass, () => this.config?.kind === 'measure' || this.config?.kind === 'meter' ? this.config : undefined);
  static properties = { hass: { attribute: false }, config: { state: true } };
  declare hass?: Hass;
  declare config?: ElementConfig;

  setConfig(input: unknown) {
    const raw = input as Partial<ElementConfig>;
    if (!raw || typeof raw !== 'object' || !raw.kind) throw new Error('Élément invalide');
    this.config = { instance: '', ...raw } as ElementConfig;
  }

  private get entityKey(): string {
    const config = this.config;
    if (!config) return '';
    if (config.kind === 'meter') return meterEntity(config.instance, 'total');
    return config.kind === 'measure' && config.role ? entityId(config.instance, config.role) : config.entity ?? '';
  }

  private moreInfo() {
    const id = this.entityKey;
    if (id && this.hass?.states[id]) this.dispatchEvent(new CustomEvent('hass-more-info', { detail: { entityId: id }, bubbles: true, composed: true }));
  }

  private toggle() {
    const id = this.entityKey, state = this.hass?.states[id];
    if (!id || !state || !available(state)) return;
    const domain = id.split('.')[0];
    void this.hass!.callService(domain === 'switch' ? 'switch' : 'homeassistant', state.state === 'on' ? 'turn_off' : 'turn_on', { entity_id: id });
  }

  private name(): string {
    const config = this.config!, state = this.hass?.states[this.entityKey];
    if (config.name) return config.name;
    if (config.kind === 'measure' && config.role) return gaugeLabel(config.role);
    if (config.kind === 'meter') return 'Compteur d’eau';
    const friendly = state?.attributes.friendly_name;
    return typeof friendly === 'string' && friendly ? friendly : config.entity ?? 'Choisir l’entité';
  }

  private icon(): string {
    const config = this.config!, state = this.hass?.states[this.entityKey];
    if (config.icon) return config.icon;
    if (config.kind === 'measure' && config.role) return iconFor(config.role);
    if (config.kind === 'meter') return 'mdi:counter';
    const icon = state?.attributes.icon;
    return typeof icon === 'string' && icon ? icon : config.kind === 'switch' ? 'mdi:toggle-switch-outline' : config.kind === 'binary' ? 'mdi:checkbox-marked-circle-outline' : 'mdi:gauge-low';
  }

  private gauge(): TemplateResult {
    const config = this.config!, state = this.hass?.states[this.entityKey], role = config.kind === 'measure' ? config.role : undefined;
    const scale = role ? userScale(role, undefined, state?.attributes) : attributeScale(state?.attributes);
    const value = numericValue(available(state) ? state!.state : undefined);
    const unit = role ? gaugeUnit(role, state?.attributes.unit_of_measurement)
      : typeof state?.attributes.unit_of_measurement === 'string' ? state.attributes.unit_of_measurement : '';
    const text = value === undefined ? '—' : state!.state, label = this.name(), icon = this.icon();
    const quality = scale && value !== undefined && role
      ? (role === 'ph' || role === 'orp' ? qualityFor(role, value, scale.min, scale.max) : role === 'pressure' && unit === 'bar' ? pressureQuality(value, scale.min, scale.max) : undefined)
      : undefined;
    const tone = role ? toneFor(role) : 'water';
    const common = { 'data-tone': tone, 'data-quality': quality?.tone ?? '' };
    const button = (content: TemplateResult, klass = 'gauge') => html`<button type=button class=${klass} data-tone=${common['data-tone']} data-quality=${common['data-quality'] || nothing} ?disabled=${!state} @click=${() => this.moreInfo()}>${content}</button>`;
    const caption = html`<span class=caption><ha-icon .icon=${icon} aria-hidden=true></ha-icon>${label}</span>`;
    if (config.display === 'value') {
      return button(html`${caption}<span class=reading-only><strong>${text}</strong>${unit ? html`<small>${unit}</small>` : nothing}</span>`, 'gauge value');
    }
    if (config.display === 'bar') {
      const pct = (v: number) => scale ? Math.min(100, Math.max(0, (v - scale.min) / (scale.max - scale.min) * 100)) : 0;
      const fmt = (v: number) => String(Math.round(v * 100) / 100).replace('.', ',');
      return button(html`<span class=bar-head><span class=bar-label><ha-icon .icon=${icon} aria-hidden=true></ha-icon>${label}</span><strong>${text}${unit ? html` <small>${unit}</small>` : nothing}</strong></span>
        <span class=bar-track>${value !== undefined && scale ? html`<i class=${`fill${quality ? ` band-${quality.tone}` : ''}`} style=${`width:${pct(value)}%`}></i>` : nothing}</span>
        ${scale ? html`<span class=bar-scale><span>${fmt(scale.min)}</span><span>${fmt(scale.max)}</span></span>` : nothing}`, 'gauge bar');
    }
    const tq = config.display === 'three_quarter';
    const start = tq ? 135 : 180, span = tq ? 270 : 180, arcLength = CIRCUMFERENCE * span / 360;
    const geometry = scale ? gaugeGeometry(value, scale.min, scale.max) : undefined;
    const rotate = `rotate(${start} 60 60)`;
    const marker = quality && scale ? arcMarker(value!, scale.min, scale.max, RADIUS, start, span) : undefined;
    return button(html`<span class=${tq ? 'dial tq' : 'dial'}>
        <svg viewBox=${tq ? '2 4 116 96' : '2 4 116 68'} role=img aria-label=${`${label} : ${text}${unit ? ` ${unit}` : ''}`}>
          <circle class=track cx=60 cy=60 r=46 fill=none stroke-width=8 stroke-linecap=round stroke-dasharray=${`${arcLength} ${CIRCUMFERENCE}`} transform=${rotate}></circle>
          ${quality && scale ? quality.bands.map(b => svg`<path class=${`band-${b.tone}`} d=${bandPath(b.from, b.to, scale.min, scale.max, RADIUS, start, span)} fill=none stroke-width=8></path>`)
            : geometry && geometry.ratio > 0 ? svg`<circle class=progress cx=60 cy=60 r=46 fill=none stroke-width=8 stroke-linecap=round stroke-dasharray=${`${arcLength * geometry.ratio} ${CIRCUMFERENCE}`} transform=${rotate}></circle>` : nothing}
          ${marker ? svg`<circle class=marker cx=${marker.x} cy=${marker.y} r=6 stroke-width=2.5></circle>` : nothing}
        </svg>
        <span class=reading><strong>${text}</strong>${unit ? html`<small>${unit}</small>` : nothing}</span>
      </span>${caption}`);
  }

  private stateText(on: boolean, known: boolean): string {
    return !known ? 'Indisponible' : this.config!.kind === 'switch' ? (on ? 'En marche' : 'Arrêté') : (on ? 'Actif' : 'Inactif');
  }

  private control(): TemplateResult {
    const config = this.config!, state = this.hass?.states[this.entityKey], known = !!state && available(state), on = state?.state === 'on';
    const name = this.name(), icon = this.icon(), commandable = config.kind === 'switch' && known;
    const label = html`<span class=control-copy><span class=control-label>${name}</span><span class=control-state><i class=state-dot aria-hidden=true></i>${this.stateText(on, known)}</span></span>`;
    switch (config.display) {
      case 'checkbox':
        return html`<label class=control data-on=${on ? 'true' : 'false'}><input type=checkbox .checked=${live(on)} ?disabled=${!commandable} @change=${() => this.toggle()} aria-label=${name}><ha-icon .icon=${icon} aria-hidden=true></ha-icon>${label}</label>`;
      case 'button':
        return html`<button type=button class="control action" data-on=${on ? 'true' : 'false'} ?disabled=${!commandable} @click=${() => this.toggle()}><ha-icon .icon=${icon} aria-hidden=true></ha-icon><span class=control-label>${name}</span></button>`;
      case 'tile':
        return html`<button type=button class="control tile" data-on=${on ? 'true' : 'false'} ?disabled=${!state} @click=${() => commandable ? this.toggle() : this.moreInfo()}><span class=icon-plate><ha-icon .icon=${icon} aria-hidden=true></ha-icon></span>${label}</button>`;
      case 'status':
        return html`<button type=button class="control status" data-on=${on ? 'true' : 'false'} ?disabled=${!state} @click=${() => this.moreInfo()}><i class=state-dot aria-hidden=true></i><ha-icon .icon=${icon} aria-hidden=true></ha-icon>${label}</button>`;
      default:
        return html`<div class=control data-on=${on ? 'true' : 'false'}><button type=button class=details ?disabled=${!state} @click=${() => this.moreInfo()}><span class=icon-plate><ha-icon .icon=${icon} aria-hidden=true></ha-icon></span>${label}</button>
          <button type=button class=${`switch${on ? ' on' : ''}`} role=switch aria-checked=${on ? 'true' : 'false'} aria-label=${name} ?disabled=${!commandable} @click=${() => this.toggle()}><span class=knob></span></button></div>`;
    }
  }

  private reading(): { text: string; unit: string; known: boolean } {
    const state = this.hass?.states[this.entityKey], known = !!state && available(state);
    const unit = typeof state?.attributes.unit_of_measurement === 'string' ? state.attributes.unit_of_measurement : '';
    return { text: known ? state!.state : '—', unit, known };
  }

  private valueControl(): TemplateResult {
    const { text, unit, known } = this.reading(), name = this.name(), icon = this.icon(), shown = `${text}${unit && known ? ` ${unit}` : ''}`;
    if (this.config!.display === 'text') return html`<button type=button class="plain" ?disabled=${!this.hass?.states[this.entityKey]} @click=${() => this.moreInfo()}><span class=control-label>${name}</span> <span class=value-text>${shown}</span></button>`;
    if (this.config!.display === 'tile') return html`<button type=button class="control tile" ?disabled=${!this.hass?.states[this.entityKey]} @click=${() => this.moreInfo()}><span class=icon-plate><ha-icon .icon=${icon} aria-hidden=true></ha-icon></span><span class=control-copy><span class=control-label>${name}</span><span class=value-big>${shown}</span></span></button>`;
    return html`<button type=button class="control row" ?disabled=${!this.hass?.states[this.entityKey]} @click=${() => this.moreInfo()}><ha-icon .icon=${icon} aria-hidden=true></ha-icon><span class=control-label>${name}</span><span class=value-text>${shown}</span></button>`;
  }

  /** Compteur d'eau : total converti et débit converti, repérés par leur identité firmware. */
  private meterControl(): TemplateResult {
    const read = (kind: 'total' | 'flow') => {
      const id = meterEntity(this.config!.instance, kind), state = this.hass?.states[id];
      const unit = typeof state?.attributes.unit_of_measurement === 'string' ? state.attributes.unit_of_measurement : '';
      return { id, known: !!state && available(state), text: state && available(state) ? state.state : '—', unit };
    };
    const total = read('total'), flow = read('flow'), name = this.name(), icon = this.icon();
    const totalText = `${total.text}${total.unit && total.known ? ` ${total.unit}` : ''}`, flowText = `${flow.text}${flow.unit && flow.known ? ` ${flow.unit}` : ''}`;
    const open = () => { const id = total.known ? total.id : flow.id; if (this.hass?.states[id]) this.dispatchEvent(new CustomEvent('hass-more-info', { detail: { entityId: id }, bubbles: true, composed: true })); };
    if (this.config!.display === 'row') return html`<button type=button class="control row" @click=${open}><ha-icon .icon=${icon} aria-hidden=true></ha-icon><span class=control-label>${name}</span><span class=value-text>${totalText} · ${flowText}</span></button>`;
    return html`<button type=button class="control tile" @click=${open}><span class=icon-plate><ha-icon .icon=${icon} aria-hidden=true></ha-icon></span><span class=control-copy><span class=control-label>${name}</span><span class=value-big>${totalText}</span><span class=control-label>Débit : ${flowText}</span></span></button>`;
  }

  private selectControl(): TemplateResult {
    const state = this.hass?.states[this.entityKey], known = !!state && available(state), name = this.name(), icon = this.icon();
    const options = Array.isArray(state?.attributes.options) ? (state!.attributes.options as unknown[]).map(String) : [];
    const choose = (option: string) => { if (known && option !== state!.state) void this.hass!.callService('select', 'select_option', { entity_id: this.entityKey, option }); };
    return html`<div class=control-stack><span class=control-head><ha-icon .icon=${icon} aria-hidden=true></ha-icon><span class=control-label>${name}</span></span>
      ${this.config!.display === 'segmented'
        ? html`<div class=segments role=group aria-label=${name}>${options.map(option => html`<button type=button class=${option === state?.state ? 'segment on' : 'segment'} aria-pressed=${option === state?.state ? 'true' : 'false'} ?disabled=${!known} @click=${() => choose(option)}>${option}</button>`)}</div>`
        : html`<select class=field aria-label=${name} ?disabled=${!known} @change=${(e: Event) => choose((e.target as HTMLSelectElement).value)}>${known ? nothing : html`<option>—</option>`}${options.map(option => html`<option value=${option} ?selected=${option === state?.state}>${option}</option>`)}</select>`}</div>`;
  }

  private numberControl(): TemplateResult {
    const state = this.hass?.states[this.entityKey], known = !!state && available(state), name = this.name(), icon = this.icon();
    const value = numericValue(known ? state!.state : undefined), min = numericValue(state?.attributes.min) ?? 0, max = numericValue(state?.attributes.max) ?? 100, step = numericValue(state?.attributes.step) ?? 1;
    const unit = typeof state?.attributes.unit_of_measurement === 'string' ? state.attributes.unit_of_measurement : '';
    const set = (next: number) => { if (known && Number.isFinite(next)) void this.hass!.callService('number', 'set_value', { entity_id: this.entityKey, value: Math.min(max, Math.max(min, next)) }); };
    const display = value === undefined ? '—' : String(value).replace('.', ',');
    const control = this.config!.display === 'slider'
      ? html`<input class=slider type=range min=${min} max=${max} step=${step} .value=${live(String(value ?? min))} ?disabled=${!known} aria-label=${name} @change=${(e: Event) => set(Number((e.target as HTMLInputElement).value))}><span class=value-text>${display}${unit ? ` ${unit}` : ''}</span>`
      : this.config!.display === 'stepper'
        ? html`<button type=button class=step aria-label="Diminuer" ?disabled=${!known} @click=${() => set((value ?? min) - step)}>−</button><span class=value-text>${display}${unit ? ` ${unit}` : ''}</span><button type=button class=step aria-label="Augmenter" ?disabled=${!known} @click=${() => set((value ?? min) + step)}>+</button>`
        : html`<input class=field type=number min=${min} max=${max} step=${step} .value=${live(value === undefined ? '' : String(value))} ?disabled=${!known} aria-label=${name} @change=${(e: Event) => set(Number((e.target as HTMLInputElement).value))}>${unit ? html`<span class=value-text>${unit}</span>` : nothing}`;
    return html`<div class=control-stack><span class=control-head><ha-icon .icon=${icon} aria-hidden=true></ha-icon><span class=control-label>${name}</span></span><div class=number-row>${control}</div></div>`;
  }

  render() {
    const config = this.config;
    if (!config) return nothing;
    if (config.kind === 'logo') {
      const dark = config.display === 'dark' || (config.display !== 'light' && this.hass?.themes?.darkMode === true);
      return html`<ha-card class=logo-card><img src=${dark ? LOGO_FLOWIO_BANNER_DARK : LOGO_FLOWIO_BANNER_LIGHT} alt="Flow.io, The Open Platform for the Connected Pool"></ha-card>`;
    }
    const missing = config.kind !== 'measure' && config.kind !== 'meter' && !config.entity;
    return html`<ha-card class=${designClass(config)}><div class=${config.display === 'value' && (config.kind === 'measure' || config.kind === 'sensor') ? 'body compact' : 'body'}>${missing
      ? html`<p class=missing>Choisir l’entité dans l’éditeur.</p>`
      : config.kind === 'measure' || config.kind === 'sensor' ? this.gauge()
      : config.kind === 'value' ? this.valueControl() : config.kind === 'select' ? this.selectControl() : config.kind === 'number' ? this.numberControl() : config.kind === 'meter' ? this.meterControl() : this.control()}</div></ha-card>`;
  }

  static styles = css`
    :host{display:block;color:var(--primary-text-color);font-family:var(--ha-font-family-body,inherit);--flowio-water:var(--flowio-water-color,var(--blue-color,var(--primary-color)));--flowio-air:var(--flowio-air-color,var(--amber-color,var(--accent-color,var(--primary-color))));--flowio-ph:var(--flowio-ph-color,var(--purple-color,var(--accent-color,var(--primary-color))));--flowio-orp:var(--flowio-orp-color,var(--cyan-color,var(--info-color,var(--primary-color))));--flowio-pressure:var(--flowio-pressure-color,var(--orange-color,var(--accent-color,var(--primary-color))))}
    ha-card{position:relative;overflow:hidden}
    .body{display:flex;justify-content:center;padding:14px 12px}
    .logo-card{border:0;background:transparent;box-shadow:none}.logo-card img{display:block;width:100%;max-width:420px;height:auto;margin:0 auto;padding:6px 12px;box-sizing:border-box}
    .missing{margin:0;color:var(--secondary-text-color)}
    button{font:inherit;color:inherit;cursor:pointer}button:disabled{cursor:default}
    .gauge{display:flex;flex-direction:column;align-items:center;gap:4px;width:120px;padding:0;border:0;background:none;touch-action:manipulation;-webkit-tap-highlight-color:transparent}
    .body.compact{padding:7px 14px}
    .gauge.value{width:100%;flex-direction:row;justify-content:space-between;align-items:center;gap:10px;text-align:start}
    .gauge.value .reading-only{min-height:0;flex:0 0 auto}
    .gauge.value .caption{min-width:0;flex:1;font-size:calc(.78rem * var(--flowio-font-scale, 1.32))}
    .gauge.bar{width:100%;align-items:stretch;gap:5px;text-align:start}
    .gauge[data-tone=water]{--flowio-accent:var(--flowio-water)}.gauge[data-tone=air]{--flowio-accent:var(--flowio-air)}.gauge[data-tone=ph]{--flowio-accent:var(--flowio-ph)}.gauge[data-tone=orp]{--flowio-accent:var(--flowio-orp)}.gauge[data-tone=pressure]{--flowio-accent:var(--flowio-pressure)}
    .dial{position:relative;width:120px;height:70px}.dial.tq{height:100px}.dial.tq .reading{justify-content:center;padding-bottom:0}
    .dial svg{display:block;width:100%;height:100%}
    .track{stroke:var(--divider-color);opacity:.6}.progress{stroke:var(--flowio-accent)}
    .band-good{stroke:#22c55e}.band-medium{stroke:#fb923c}.band-bad{stroke:#ef4444}.band-watch{stroke:#facc15}
    .marker{fill:#fff;stroke:#0a3055}
    .reading{position:absolute;inset:0;display:flex;flex-direction:column;align-items:center;justify-content:flex-end;padding-bottom:2px;pointer-events:none}
    .reading strong{font-size:calc(1.2rem * var(--flowio-font-scale, 1.32));font-weight:600;line-height:1;font-variant-numeric:tabular-nums;letter-spacing:-.03em}
    .reading small{font-size:calc(.66rem * var(--flowio-font-scale, 1.32));color:var(--secondary-text-color)}
    .reading-only{display:flex;align-items:baseline;justify-content:center;gap:3px;min-height:36px}
    .reading-only strong{font-size:calc(1.5rem * var(--flowio-font-scale, 1.32));font-weight:600;line-height:1;font-variant-numeric:tabular-nums;color:var(--flowio-accent,inherit)}
    .reading-only small{font-size:calc(.7rem * var(--flowio-font-scale, 1.32));color:var(--secondary-text-color)}
    .caption{display:flex;align-items:center;gap:4px;font-size:calc(.72rem * var(--flowio-font-scale, 1.32));color:var(--secondary-text-color)}
    .caption ha-icon{--mdc-icon-size:15px;color:var(--flowio-accent)}
    .bar-head{display:flex;justify-content:space-between;align-items:baseline;gap:8px;font-size:calc(.78rem * var(--flowio-font-scale, 1.32))}
    .bar-label{display:flex;align-items:center;gap:4px;font-weight:600}.bar-label ha-icon{--mdc-icon-size:15px;color:var(--flowio-accent)}
    .bar-head small{font-weight:400;opacity:.8}
    .bar-track{position:relative;display:block;height:10px;border-radius:5px;background:var(--divider-color)}
    .bar-track i{position:absolute;top:0;bottom:0;left:0;display:block;border-radius:5px;background:var(--flowio-accent)}
    .bar-track i.band-good{background:#22c55e}.bar-track i.band-watch{background:#facc15}.bar-track i.band-medium{background:#fb923c}.bar-track i.band-bad{background:#ef4444}
    .bar-scale{display:flex;justify-content:space-between;font-size:calc(.64rem * var(--flowio-font-scale, 1.32));color:var(--secondary-text-color)}
    .control{display:flex;align-items:center;gap:12px;width:100%;min-width:0;box-sizing:border-box;background:none;border:0;padding:0;text-align:left}
    .control .details{flex:1;min-width:0;display:flex;align-items:center;gap:10px;text-align:left;border:0;background:none;padding:0;min-height:44px}
    .control-copy{display:flex;flex-direction:column;gap:4px;min-width:0}
    .control-label{font-size:calc(.83rem * var(--flowio-font-scale, 1.32));font-weight:600;overflow-wrap:anywhere}
    .control-state{display:flex;align-items:center;gap:6px;font-size:calc(.7rem * var(--flowio-font-scale, 1.32));color:var(--secondary-text-color)}
    .state-dot{width:6px;height:6px;border-radius:50%;background:var(--secondary-text-color)}
    .control[data-on=true] .state-dot{background:var(--success-color,#22c55e)}
    .icon-plate{display:inline-flex;align-items:center;justify-content:center;flex-shrink:0;width:38px;height:38px;border-radius:13px;background:var(--secondary-background-color)}
    .control[data-on=true] .icon-plate{color:var(--primary-color)}
    .switch{position:relative;flex-shrink:0;width:58px;height:32px;border:0;border-radius:999px;background:var(--divider-color);padding:3px;display:inline-flex;align-items:center}
    .switch .knob{width:26px;height:26px;border-radius:50%;background:var(--card-background-color,#fff);box-shadow:0 1px 3px rgba(0,0,0,.22);transition:transform 180ms ease}
    .switch.on{background:var(--primary-color)}.switch.on .knob{transform:translateX(26px)}.switch:disabled{opacity:.45}
    label.control{cursor:pointer}label.control input{width:20px;height:20px}
    .control.action{justify-content:center;padding:10px 14px;border:1px solid var(--divider-color);border-radius:12px}
    .control.action[data-on=true]{background:var(--primary-color);color:var(--text-primary-color,#fff)}
    .control.tile{padding:12px;border:1px solid var(--divider-color);border-radius:16px}
    .control.tile[data-on=true]{border-color:var(--primary-color)}
    .control.status{gap:8px}
    .plain{border:0;background:none;padding:0;text-align:left}.value-text{font-weight:600;font-variant-numeric:tabular-nums}
    .value-big{font-size:calc(1.05rem * var(--flowio-font-scale, 1.32));font-weight:600;font-variant-numeric:tabular-nums}
    .control.row{padding:4px 0;border:0;background:none;text-align:left}.control.row .control-label{flex:1}.control.row ha-icon{--mdc-icon-size:20px;color:var(--secondary-text-color)}
    .control-stack{display:flex;flex-direction:column;gap:8px;width:100%;min-width:0}
    .control-head{display:flex;align-items:center;gap:8px}.control-head ha-icon{--mdc-icon-size:20px;color:var(--secondary-text-color)}
    .field option{background:var(--card-background-color,#fff);color:var(--primary-text-color,#000)}
    .field{width:100%;box-sizing:border-box;padding:8px 10px;border:1px solid var(--divider-color);border-radius:10px;background:var(--secondary-background-color);color:inherit;font:inherit}
    .segments{display:flex;flex-wrap:wrap;gap:6px}
    .segment{flex:1 1 auto;padding:8px 12px;border:1px solid var(--divider-color);border-radius:10px;background:none}
    .segment.on{background:var(--primary-color);border-color:var(--primary-color);color:var(--text-primary-color,#fff)}
    .number-row{display:flex;align-items:center;gap:10px}.slider{flex:1;min-width:0}
    .step{width:40px;height:40px;border:1px solid var(--divider-color);border-radius:50%;background:none;font-size:1.3rem;line-height:1}
    ha-card.flowio .field{background:rgba(255,255,255,.1);color:#fff;border-color:rgba(255,255,255,.25)}ha-card.flowio .field option{background:#0a3055;color:#fff}
    ha-card.flowio .segment,ha-card.flowio .step{border-color:rgba(255,255,255,.3)}ha-card.flowio .control-head ha-icon,ha-card.flowio .control.row ha-icon{color:rgba(255,255,255,.8)}
    ha-card.flowio .track{stroke:rgba(255,255,255,.16);opacity:1}
    ha-card.flowio .bar-track{background:rgba(255,255,255,.16)}
    ha-card.flowio .bar-scale{color:rgba(255,255,255,.7)}
    ha-card.flowio .reading strong,ha-card.flowio .reading-only strong{color:#fff}
    ha-card.flowio .reading small,ha-card.flowio .reading-only small{color:rgba(255,255,255,.75)}
    ha-card.flowio .caption{color:rgba(255,255,255,.88);text-transform:uppercase;letter-spacing:.08em;font-weight:600}
    ha-card.flowio .gauge[data-tone=water]{--flowio-accent:#38d0e8}ha-card.flowio .gauge[data-tone=orp]{--flowio-accent:#34d399}ha-card.flowio .gauge[data-tone=air]{--flowio-accent:#fbbf24}ha-card.flowio .gauge[data-tone=ph]{--flowio-accent:#c084fc}ha-card.flowio .gauge[data-tone=pressure]{--flowio-accent:#fb923c}
  `;
}

if (!customElements.get('flowio-element')) customElements.define('flowio-element', FlowioElement);
