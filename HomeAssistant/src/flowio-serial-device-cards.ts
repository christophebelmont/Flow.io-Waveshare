import './flowio-machine';
import { designClass, designField } from './design';
import { EditorInstances, controllerField } from './instance';
import { InstanceController } from './instance';
import { FlowioSectionElement } from './section-element';
import { LitElement, html, css, nothing, svg } from 'lit';
import { ensureHaElements } from './ha-controls';
import type { Hass } from './model';
import {
  compressorFrequencyId, deviceMetricId, faultStatus,
  heaterStatus, nextTarget, operationMode, operationModeIndex, operationModeIcon, dialFraction, waterFlowId, defrostId, normalizeSerialDeviceConfig, numericMetric,
  numericValue, powerEntity, powerState, reading, setpointEntity, targetAllowed, targetRange, withStep, speedUnit, pumpPowerId, telemetry, genericHeatPump, heatPumpFaults, telemetryNumber, diagnosticsId, modeEntity, modeOptions,
  type EntityStates, type SerialCardKind, type SerialDeviceCardConfig,
  type TargetRange
} from './serial-device-model';

/** Ligne d'un bloc : valeur numérique (°C par défaut) ou texte calculé (ex. code défaut). */
interface BlockLine { arrow?: string; offset: number; name: string; unit?: string; decimals?: number; text?: (states: EntityStates, prefix: string, slot: number) => string;
  /** Clé de télémétrie utilisée si la mesure n'est pas diffusée. */ key?: string; entity?: string }

/** Pure HA frontend controls; Flow.io keeps all RS485 sequencing and safety. */
abstract class FlowioSerialDeviceCard extends FlowioSectionElement {
  readonly instanceResolver = new InstanceController(this, () => this.hass, () => this.config);
  static properties = {
    hass: { attribute: false }, config: { state: true },
    busy: { state: true }, error: { state: true },
    notice: { state: true }, sliderDraft: { state: true }
  };
  declare hass?: Hass;
  protected abstract readonly kind: SerialCardKind;
  private config?: SerialDeviceCardConfig;
  private busy = false;
  private error = '';
  private notice = '';
  private sliderDraft?: number;

  setConfig(input: unknown) {
    this.config = normalizeSerialDeviceConfig(input, this.kind);
    this.error = ''; this.notice = ''; this.sliderDraft = undefined;
  }
  getCardSize() { return this.kind === 'polytropic' ? 5 : 4; }
  getGridOptions() { return { columns: 12, min_columns: 6 }; }

  connectedCallback() {
    super.connectedCallback();
    void ensureHaElements(['ha-icon', 'ha-button', 'ha-switch']).catch(error => {
      console.error('[flowio] Contrôles Home Assistant indisponibles', error);
      this.error = 'Contrôles Home Assistant indisponibles. Actualiser le tableau de bord.';
    });
  }

  private more(entityId: string) {
    if (!this.hass?.states[entityId]) return;
    this.dispatchEvent(new CustomEvent('hass-more-info', {
      detail: { entityId }, bubbles: true, composed: true
    }));
  }

  private async togglePower(event: Event) {
    const config = this.config, hass = this.hass;
    if (!config || !hass || this.busy) return;
    const wasOn = powerState(hass.states, powerEntity(config));
    // No optimistic ON indication: wait for actual HA/Flow.io feedback.
    (event.target as HTMLInputElement).checked = wasOn === true;
    if (wasOn === undefined) return;
    this.busy = true; this.error = ''; this.notice = '';
    try {
      await hass.callService('switch', wasOn ? 'turn_off' : 'turn_on', {
        entity_id: powerEntity(config)
      });
      this.notice = 'Commande transmise ; attendre le retour d’état de Flow.io.';
    } catch {
      this.error = 'Commande refusée ou impossible. Vérifier la connexion.';
    } finally {
      this.busy = false;
    }
  }

  private async changeTarget(value: number) {
    const config = this.config, hass = this.hass;
    if (!config || !hass || this.busy) return;
    const bounds = targetRange(hass.states[setpointEntity(config)]);
    if (!targetAllowed(bounds, value)) {
      this.error = 'Consigne hors limites ou entité Home Assistant indisponible.';
      this.sliderDraft = undefined;
      return;
    }
    this.busy = true; this.error = ''; this.notice = '';
    try {
      await hass.callService('number', 'set_value', {
        entity_id: setpointEntity(config), value
      });
      this.notice = 'Consigne envoyée ; la valeur réellement mesurée peut évoluer progressivement.';
    } catch {
      this.error = 'Consigne refusée ou indisponible. Vérifier Flow.io.';
    } finally {
      this.busy = false; this.sliderDraft = undefined;
    }
  }

  private async changeMode(event: Event) {
    const config = this.config, hass = this.hass, select = event.target as HTMLSelectElement;
    if (!config || !hass || this.busy) return;
    const entity = modeEntity(config), options = modeOptions(hass.states[entity]), chosen = select.value;
    select.value = hass.states[entity]?.state ?? '';
    if (!options.includes(chosen) || chosen === hass.states[entity]?.state) return;
    this.busy = true; this.error = ''; this.notice = '';
    try {
      await hass.callService('select', 'select_option', { entity_id: entity, option: chosen });
      this.notice = 'Mode envoyé ; attendre le retour d’état de Flow.io.';
    } catch {
      this.error = 'Changement de mode refusé ou impossible. Vérifier Flow.io.';
    } finally {
      this.busy = false;
    }
  }

  private adjust(direction: -1 | 1, bounds: TargetRange | undefined, value: number | undefined) {
    if (!bounds || value === undefined) return;
    const next = nextTarget(value, direction, bounds);
    if (next !== value) void this.changeTarget(next);
  }

  /** Entité absente de HA = mesure non diffusée par le firmware (page « Diffusion des données »), distincte d'une valeur indisponible. */
  private shown(value: string, entityId: string): string {
    return value === 'Indisponible' && !this.hass?.states[entityId] ? 'Non diffusée vers HA' : value;
  }
  private readingTile(label: string, value: string, icon: string, entityId: string) {
    return html`<button type="button" class="reading-tile" ?disabled=${!this.hass?.states[entityId]}
      @click=${() => this.more(entityId)}>
      <ha-icon .icon=${icon} aria-hidden="true"></ha-icon>
      <span class="tile-text"><span class="tile-label">${label}</span><strong>${this.shown(value, entityId)}</strong></span>
    </button>`;
  }


  /** Le ventilateur de la PAC tourne quand le compresseur tourne (ou si sa fréquence n'est pas diffusée) ; la pompe tourne quand elle est en marche. */
  private machineRunning(on: boolean | undefined, heat: boolean): boolean {
    if (on !== true) return false;
    if (!heat || !this.config || !this.hass) return true;
    const hz = numericValue(this.hass.states[compressorFrequencyId(this.config.instance, this.config.device_slot)]);
    return hz === undefined || hz > 0;
  }

  /** Arc de cercle SVG (angles en degrés, 0° = droite, sens horaire). */
  private arc(radius: number, start: number, sweep: number): string {
    const point = (angle: number) => [60 + radius * Math.cos(angle * Math.PI / 180), 60 + radius * Math.sin(angle * Math.PI / 180)];
    const [x1, y1] = point(start), [x2, y2] = point(start + sweep);
    return 'M' + x1.toFixed(2) + ' ' + y1.toFixed(2) + ' A' + radius + ' ' + radius + ' 0 ' + (sweep > 180 ? 1 : 0) + ' 1 ' + x2.toFixed(2) + ' ' + y2.toFixed(2);
  }
  private indicator(label: string, icon: string, active: boolean | undefined, entityId?: string, detail?: string) {
    return html`<button type="button" class="indicator" data-state=${active === undefined ? 'unknown' : active ? 'on' : 'off'}
      title=${label + (detail ? ' : ' + detail : '')}
      aria-label=${label + (detail ? ' ' + detail : '') + ' : ' + (active === undefined ? 'indisponible' : active ? 'actif' : 'inactif')}
      ?disabled=${!entityId || !this.hass?.states[entityId]} @click=${() => entityId && this.more(entityId)}>
      <ha-icon .icon=${icon} aria-hidden="true"></ha-icon>${detail ? html`<em>${detail}</em>` : nothing}<span>${label}</span></button>`;
  }
  private block(icon: string, label: string, lines: BlockLine[], wide = false) {
    const prefix = this.config!.instance, slot = this.config!.device_slot;
    const t = telemetry(this.hass!.states, this.config!);
    return html`<div class="block" data-wide=${wide}><div class="block-head"><ha-icon .icon=${icon} aria-hidden="true"></ha-icon><span>${label}</span></div>
      <div class="block-lines">${lines.map(line => {
        const { states } = this.hass!;
        const metricId = deviceMetricId(prefix, slot, line.offset);
        // Une mesure non diffusée vers Home Assistant est lue dans le capteur de diagnostic.
        const fallback = line.key && !states[metricId];
        const value = line.text ? line.text(states, prefix, slot) :
          reading(fallback ? telemetryNumber(t, line.key!) : numericMetric(states, prefix, slot, line.offset),
            line.unit ?? '°C', line.decimals ?? 0);
        return this.blockLine(line.arrow ?? '', line.name, value,
          line.entity ?? (fallback ? diagnosticsId(this.config!) : metricId));
      })}</div></div>`;
  }
  private blockLine(arrow: string, name: string, value: string, entityId: string) {
    return html`<button type="button" class="block-line" ?disabled=${!this.hass?.states[entityId]} @click=${() => this.more(entityId)}>
      <span class="arrow" aria-hidden="true">${arrow}</span><span class="block-name">${name}</span><strong>${this.shown(value, entityId)}</strong></button>`;
  }

  private heater(config: SerialDeviceCardConfig, hass: Hass) {
    const prefix = config.instance, slot = config.device_slot;
    const target = numericValue(hass.states[setpointEntity(config)]);
    const bounds = targetRange(hass.states[setpointEntity(config)]);
    const metric = (offset: number) => deviceMetricId(prefix, slot, offset);
    // PHNIX / Fairland : la température non diffusée est lue dans la télémétrie.
    const waterMetric = hass.states[metric(19)] ? metric(19) : undefined;
    const water = waterMetric ? numericMetric(hass.states, prefix, slot, 19) : telemetryNumber(telemetry(hass.states, config), 'water_in');
    const flag = (id: string) => powerState(hass.states, id);
    const hz = numericValue(hass.states[compressorFrequencyId(prefix, slot)]);
    const fan = numericMetric(hass.states, prefix, slot, 29);
    const modeIndex = operationModeIndex(hass.states, prefix, slot);
    const modes = modeOptions(hass.states[modeEntity(config)]);
    const START = 135, SPAN = 270, R = 48;
    const targetFraction = dialFraction(target, bounds), waterFraction = dialFraction(water, bounds);
    const marker = waterFraction === undefined ? undefined : (START + SPAN * waterFraction) * Math.PI / 180;
    return html`
      ${genericHeatPump(telemetry(hass.states, config)) ? this.genericHeater(config, hass) : this.polytropicHeater(config, hass, modes, modeIndex, metric, flag, fan, hz)}
      <div class="dial">
        <div class="dial-face">
          <svg viewBox="6 6 108 98" role="img" aria-label=${'Température de l’eau ' + reading(water, '°C') + ', consigne ' + reading(target, '°C')}>
            <defs><linearGradient id="dial-heat" x1="0" y1="1" x2="1" y2="0"><stop offset="0" stop-color="#f6c343"/><stop offset="1" stop-color="#f26a1b"/></linearGradient></defs>
            <path class="dial-track" d=${this.arc(R, START, SPAN)} />
            ${targetFraction ? svg`<path class="dial-fill" stroke="url(#dial-heat)" d=${this.arc(R, START, Math.max(1, SPAN * targetFraction))} />` : nothing}
            ${marker === undefined ? nothing : svg`<circle class="dial-marker" cx=${60 + R * Math.cos(marker)} cy=${60 + R * Math.sin(marker)} r="5.5"/>`}
          </svg>
          <button type="button" class="dial-center" ?disabled=${!hass.states[waterMetric ?? diagnosticsId(config)]} @click=${() => this.more(waterMetric ?? diagnosticsId(config))}>
            <span class="dial-label">Eau</span><strong>${reading(water, '°C')}</strong>
          </button>
        </div>
        <div class="dial-target">
          <span class="target-label">Consigne</span>
          <div class="target-controls">
            <ha-button appearance="outlined" .disabled=${this.busy || !bounds || target === undefined || target <= bounds.min}
              .accessibleLabel=${'Diminuer la consigne'} @click=${() => this.adjust(-1, bounds, target)}>−</ha-button>
            <button type="button" class="target-pill" ?disabled=${!hass.states[setpointEntity(config)]}
              @click=${() => this.more(setpointEntity(config))}><ha-icon icon="mdi:thermometer" aria-hidden="true"></ha-icon>${reading(target, '°C', 1)}</button>
            <ha-button appearance="outlined" .disabled=${this.busy || !bounds || target === undefined || target >= bounds.max}
              .accessibleLabel=${'Augmenter la consigne'} @click=${() => this.adjust(1, bounds, target)}>+</ha-button>
          </div>
        </div>
      </div>
      ${genericHeatPump(telemetry(hass.states, config)) ? this.genericBlocks(config) : html`<div class="blocks">
        ${this.block('mdi:water-thermometer', 'Eau', [{ arrow: '→', offset: 19, name: 'Entrée' }, { arrow: '←', offset: 20, name: 'Sortie' }])}
        ${this.block('mdi:weather-partly-cloudy', 'Extérieur', [{ offset: 22, name: 'Air' }])}
        ${this.block('mdi:engine-outline', 'Compresseur', [{ arrow: '→', offset: 17, name: 'Sortie' }, { arrow: '←', offset: 18, name: 'Entrée' }, { offset: 23, name: 'IPM' }])}
        ${this.block('mdi:snowflake-melt', 'Échangeur', [{ offset: 21, name: 'Coil' }])}
        ${this.block('mdi:flash-outline', 'Électrique', [{ offset: 24, name: 'Tension', unit: 'V' }, { offset: 25, name: 'Courant', unit: 'A', decimals: 1 }, { offset: 26, name: 'Défaut', text: faultStatus }], true)}
      </div>`}
    `;
  }

  /** PAC Polytropic : présentation d'origine. */
  private polytropicHeater(config: SerialDeviceCardConfig, hass: Hass, modes: string[], modeIndex: number | undefined,
                           metric: (offset: number) => string, flag: (id: string) => boolean | undefined,
                           fan: number | undefined, hz: number | undefined) {
    const prefix = config.instance, slot = config.device_slot;
    return html`
      ${modes.length ? html`<div class="status-line">
        <select class="mode-select" aria-label="Mode de fonctionnement" ?disabled=${this.busy}
          .value=${hass.states[modeEntity(config)].state} @change=${this.changeMode}>
          ${modes.map(mode => html`<option value=${mode} ?selected=${mode === hass.states[modeEntity(config)].state}>${mode}</option>`)}
        </select></div>` : nothing}
      <div class="indicators">
        ${this.indicator(hass.states[modeEntity(config)]?.state ?? operationMode(hass.states, prefix, slot), operationModeIcon(modeIndex), modeIndex === undefined ? undefined : modeIndex > 0, metric(27))}
        ${this.indicator('Circulation d’eau', 'mdi:waves-arrow-right', flag(waterFlowId(prefix, slot)), waterFlowId(prefix, slot))}
        ${this.indicator('Ventilateur 1', 'mdi:fan', fan === undefined ? undefined : fan > 0, metric(29), fan === undefined ? undefined : reading(fan, '', 0))}
        ${this.indicator('Compresseur', 'mdi:engine-outline', hz === undefined ? undefined : hz > 0, compressorFrequencyId(prefix, slot))}
        ${this.indicator('Dégivrage', 'mdi:snowflake-melt', flag(defrostId(prefix, slot)), defrostId(prefix, slot))}
      </div>`;
  }

  /** PAC PHNIX ou Fairland : mode, débit, compresseur et dégivrage lus dans leur télémétrie. */
  private genericHeater(config: SerialDeviceCardConfig, hass: Hass) {
    const t = telemetry(hass.states, config), modes = modeOptions(hass.states[modeEntity(config)]);
    const diagnostics = diagnosticsId(config), on = powerState(hass.states, powerEntity(config));
    const bool = (key: string) => typeof t[key] === 'boolean' ? t[key] as boolean : undefined;
    const hz = telemetryNumber(t, 'compressor_frequency');
    const flow = bool('water_flow') ?? (typeof t.hp_water_flow === 'boolean' ? !t.hp_water_flow : undefined);
    const compressor = bool('compressor_running') ?? (hz === undefined ? undefined : hz > 0);
    return html`
      ${modes.length ? html`<div class="status-line">
        <select class="mode-select" aria-label="Mode de fonctionnement" ?disabled=${this.busy}
          .value=${hass.states[modeEntity(config)].state} @change=${this.changeMode}>
          ${modes.map(mode => html`<option value=${mode} ?selected=${mode === hass.states[modeEntity(config)].state}>${mode}</option>`)}
        </select></div>` : nothing}
      <div class="indicators">
        ${this.indicator(hass.states[modeEntity(config)]?.state ?? 'Mode', 'mdi:thermostat', on, modeEntity(config))}
        ${this.indicator('Circulation d’eau', 'mdi:waves-arrow-right', flow, diagnostics)}
        ${this.indicator('Compresseur', 'mdi:engine-outline', compressor, diagnostics, hz === undefined ? undefined : reading(hz, 'Hz', 0))}
        ${this.indicator('Dégivrage', 'mdi:snowflake-melt', bool('defrost'), diagnostics)}
        ${this.indicator('Défaut', 'mdi:alert-outline', heatPumpFaults(t) === 'Indisponible' ? undefined : heatPumpFaults(t) !== 'Aucun', diagnostics)}
      </div>`;
  }
  private genericBlocks(config: SerialDeviceCardConfig) {
    const faults = heatPumpFaults(telemetry(this.hass!.states, config));
    return html`<div class="blocks">
        ${this.block('mdi:water-thermometer', 'Eau', [{ arrow: '→', offset: 19, key: 'water_in', name: 'Entrée' }, { arrow: '←', offset: 20, key: 'water_out', name: 'Sortie' }])}
        ${this.block('mdi:weather-partly-cloudy', 'Extérieur', [{ offset: 22, key: 'ambient', name: 'Air' }])}
        ${this.block('mdi:engine-outline', 'Compresseur', [{ offset: 25, key: 'current', name: 'Courant', unit: 'A', decimals: 1 }])}
        ${this.block('mdi:snowflake-melt', 'Échangeur', [{ offset: 21, key: 'coil', name: 'Coil' }])}
        ${this.block('mdi:alert-outline', 'Défauts', [{ offset: 26, name: 'Actifs', text: () => faults, entity: diagnosticsId(config) }], true)}
      </div>`;
  }

  private pump(config: SerialDeviceCardConfig, hass: Hass) {
    const prefix = config.instance, slot = config.device_slot;
    const observed = deviceMetricId(prefix, slot, 1);
    const setpoint = hass.states[setpointEntity(config)];
    const target = numericValue(setpoint), unit = speedUnit(setpoint), percent = unit === '%';
    const range = targetRange(setpoint);
    const bounds = percent ? range : withStep(range, config.speed_step);
    const power = pumpPowerId(config);
    const slider = this.sliderDraft ?? target;
    const canChange = !!bounds && target !== undefined && !this.busy;
    const presets = [
      { label: 'Éco', speed: percent ? config.eco_percent : config.eco_rpm, icon: 'mdi:leaf' },
      { label: 'Normal', speed: percent ? config.normal_percent : config.normal_rpm, icon: 'mdi:waves' },
      { label: 'Boost', speed: percent ? config.boost_percent : config.boost_rpm, icon: 'mdi:rocket-launch-outline' }
    ];
    return html`
      <div class="readings">
        ${this.readingTile('Vitesse réelle', reading(numericMetric(hass.states, prefix, slot, 1), unit, 0), 'mdi:speedometer', observed)}
        ${this.readingTile('Vitesse demandée', reading(target, unit, 0), 'mdi:target', setpointEntity(config))}
        ${hass.states[power] ? this.readingTile('Puissance', reading(numericValue(hass.states[power]), 'W', 0), 'mdi:flash', power) : nothing}
      </div>
      <div class="speed-panel">
        <div class="speed-heading"><span>Vitesse</span><strong>${reading(slider, unit, 0)}</strong></div>
        <div class="speed-input">
          <ha-button appearance="outlined" .disabled=${!canChange || target! <= bounds!.min}
            .accessibleLabel=${'Diminuer la vitesse'} @click=${() => this.adjust(-1, bounds, target)}>−</ha-button>
          <input type="range" aria-label="Vitesse de la pompe (consigne)"
            min=${bounds?.min ?? 0} max=${bounds?.max ?? 1} step=${bounds?.step ?? 1}
            .value=${String(slider ?? bounds?.min ?? 0)} ?disabled=${!canChange}
            @input=${(event: Event) => { this.sliderDraft = Number((event.target as HTMLInputElement).value); }}
            @change=${(event: Event) => { void this.changeTarget(Number((event.target as HTMLInputElement).value)); }}/>
          <ha-button appearance="outlined" .disabled=${!canChange || target! >= bounds!.max}
            .accessibleLabel=${'Augmenter la vitesse'} @click=${() => this.adjust(1, bounds, target)}>+</ha-button>
        </div>
        <div class="speed-limits">
          <span>${bounds ? reading(bounds.min, unit, 0) : '—'}</span>
          <span>${bounds ? reading(bounds.max, unit, 0) : '—'}</span>
        </div>
      </div>
      <div class="presets" aria-label="Vitesses prédéfinies">
        ${presets.map(preset => html`<button type="button" class="preset"
          aria-pressed=${target === preset.speed ? 'true' : 'false'}
          ?disabled=${this.busy || !targetAllowed(bounds, preset.speed)}
          @click=${() => { void this.changeTarget(preset.speed); }}>
          <ha-icon .icon=${preset.icon} aria-hidden="true"></ha-icon>
          <strong>${preset.label}</strong><span>${reading(preset.speed, unit, 0)}</span>
        </button>`)}
      </div>
    `;
  }

  protected renderSection() {
    const config = this.config, hass = this.hass;
    if (!config || !hass) return html`<ha-card><div class="body">En attente de Home Assistant…</div></ha-card>`;
    const on = powerState(hass.states, powerEntity(config));
    const heat = this.kind === 'polytropic';
    return html`<ha-card class=${designClass(this.config)}>
      <div class="header">
        <flowio-machine kind=${heat ? 'heatpump' : 'pump'} label=${heat ? 'Pompe à chaleur' : 'Pompe de filtration'} .running=${this.machineRunning(on, heat)}></flowio-machine>
        <div class="heading"><h3>${config.title}</h3><p>${heat ? 'Pompe à chaleur' : 'Pompe de filtration à vitesse variable'}</p></div>
        ${heat ? html`<span class="status" data-active=${heaterStatus(hass.states, config) === 'En chauffe'}>${heaterStatus(hass.states, config)}</span>` : nothing}
        ${config.show_switch ? html`<ha-switch .checked=${on === true} .disabled=${this.busy || on === undefined}
          aria-label="Marche / arrêt" @change=${this.togglePower}></ha-switch>` : nothing}
      </div>
      <div class="body">
        ${heat ? this.heater(config, hass) : this.pump(config, hass)}
        ${this.error ? html`<p class="error" role="alert">${this.error}</p>` : nothing}
        ${this.notice ? html`<p class="notice" role="status">${this.notice}</p>` : nothing}
      </div>
    </ha-card>`;
  }

  static styles = css`
    :host{display:block;container-type:inline-size;color:var(--primary-text-color);font-family:var(--ha-font-family-body,inherit)}
    ha-card{overflow:hidden;border-radius:var(--ha-card-border-radius,18px)}
    .header{display:flex;align-items:center;gap:12px;padding:10px 14px;border-bottom:1px solid var(--divider-color);background:linear-gradient(125deg,color-mix(in srgb,var(--primary-color) 10%,var(--ha-card-background,var(--card-background-color))),var(--ha-card-background,var(--card-background-color)))}
    flowio-machine{flex:0 0 64px;width:64px}
    .heading{min-width:0;flex:1}
    .heading h3{margin:0;font-size:calc(1.03rem * var(--flowio-font-scale,1.32));line-height:1.28;overflow-wrap:anywhere}
    .heading p{margin:4px 0 0;color:var(--secondary-text-color);font-size:calc(.72rem * var(--flowio-font-scale,1.32));line-height:1.3}
    .body{padding:12px 14px;display:flex;flex-direction:column;gap:10px}
    .status-line{display:flex;justify-content:flex-end}
    .mode-select option{background:var(--card-background-color,#fff);color:var(--primary-text-color,#000)}
    ha-card.flowio .mode-select option{background:#0a3055;color:#fff}
    .mode-select{min-width:0;width:100%;padding:6px 8px;border:1px solid var(--divider-color);border-radius:10px;background:var(--ha-card-background,var(--card-background-color));color:inherit;font:inherit;font-size:calc(.78rem * var(--flowio-font-scale,1.32))}
    .status{border-radius:999px;padding:5px 12px;background:var(--secondary-background-color);color:var(--secondary-text-color);font-weight:650;font-size:calc(.72rem * var(--flowio-font-scale,1.32))}
    .status[data-active=true]{color:var(--success-color,#2e7d32);background:color-mix(in srgb,var(--success-color,#2e7d32) 13%,transparent)}
    .readings{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:1px;background:var(--divider-color);border-radius:10px;overflow:hidden}
    .readings > .reading-tile:last-child:nth-child(odd) { grid-column: 1 / -1; }
    .reading-tile,.target-box{min-width:0;display:flex;align-items:center;gap:11px;padding:12px;background:var(--ha-card-background,var(--card-background-color));font:inherit;color:inherit;text-align:left;border:0}
    .reading-tile:not(:disabled){cursor:pointer}
    .reading-tile:not(:disabled):hover{color:var(--primary-color)}
    .reading-tile ha-icon{flex-shrink:0;color:var(--primary-color);--mdc-icon-size:21px}
    .tile-text{min-width:0;display:flex;flex-direction:column;gap:5px}
    .tile-label,.target-label{color:var(--secondary-text-color);font-size:calc(.7rem * var(--flowio-font-scale,1.32));line-height:1.3}
    .tile-text strong{font-size:calc(.98rem * var(--flowio-font-scale,1.32));font-variant-numeric:tabular-nums;overflow-wrap:anywhere}
    .target-controls{display:flex;gap:6px;align-items:center;max-width:100%}
    ha-button{--ha-button-border-radius:10px}
    .indicators{display:grid;grid-template-columns:repeat(5,minmax(0,1fr));gap:6px}
    .indicator{display:flex;flex-direction:column;align-items:center;gap:2px;padding:5px 2px;border:1px solid var(--divider-color);border-radius:12px;background:transparent;color:var(--disabled-text-color,#9aa0a6);font:inherit;cursor:pointer;min-width:0}
    .indicator span{display:none;font-size:calc(.56rem * var(--flowio-font-scale,1.32));line-height:1.2;text-align:center;overflow-wrap:anywhere}
    .indicator ha-icon{--mdc-icon-size:20px}
    .indicator[data-state=on]{color:var(--primary-color);border-color:var(--primary-color);background:color-mix(in srgb,var(--primary-color) 10%,transparent)}
    .indicator:disabled{cursor:default}
    .dial{display:flex;flex-wrap:wrap;align-items:center;justify-content:center;gap:8px 18px}
    .dial-face{position:relative;width:min(100%,150px)}
    .dial-face svg{display:block;width:100%;height:auto}
    .dial-track,.dial-fill{fill:none;stroke-width:9;stroke-linecap:round}
    .dial-track{stroke:var(--divider-color)}
    .dial-marker{fill:var(--ha-card-background,var(--card-background-color,#1c1c1c));stroke:var(--primary-text-color,#fff);stroke-width:2}
    .dial-center{position:absolute;left:50%;top:50%;transform:translate(-50%,-50%);display:flex;flex-direction:column;align-items:center;border:0;background:transparent;color:inherit;font:inherit;cursor:pointer}
    .dial-center strong{font-size:calc(1.15rem * var(--flowio-font-scale,1.32));font-variant-numeric:tabular-nums}
    .dial-label{color:var(--secondary-text-color);font-size:calc(.7rem * var(--flowio-font-scale,1.32))}
    .dial-target{display:flex;flex-direction:column;align-items:center;gap:6px}
    .target-pill{display:inline-flex;align-items:center;gap:4px;padding:6px 12px;border:0;border-radius:999px;background:#f26a1b;color:#fff;font:inherit;font-weight:700;font-size:calc(.95rem * var(--flowio-font-scale,1.32));cursor:pointer}
    .target-pill ha-icon{--mdc-icon-size:18px}
    .target-pill:disabled{opacity:.5;cursor:default}
    .block-lines{display:flex;flex-direction:column}
    .block-line{width:100%}
    .block-line strong{white-space:nowrap}
    .block[data-wide=true]{grid-column:1/-1}
    .block[data-wide=true] .block-line{flex-direction:column;align-items:flex-start;gap:0}
    .block[data-wide=true] .block-lines{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:0 10px}
    .indicator em{font-style:normal;font-size:calc(.68rem * var(--flowio-font-scale,1.32));font-weight:700;font-variant-numeric:tabular-nums;line-height:1.1}
    .blocks{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:6px}
    .block{display:flex;flex-direction:column;gap:0;padding:7px 9px;border:1px solid var(--divider-color);border-radius:12px;min-width:0}
    .block-head{display:flex;align-items:center;gap:6px;color:var(--secondary-text-color);font-size:calc(.7rem * var(--flowio-font-scale,1.32));margin-bottom:2px}
    .block-head ha-icon{color:var(--primary-color);--mdc-icon-size:18px}
    .block-line{display:flex;align-items:center;gap:6px;padding:1px 0;border:0;background:transparent;color:inherit;font:inherit;text-align:left;cursor:pointer}
    .block-line:disabled{cursor:default}
    .block-name{flex:1;color:var(--secondary-text-color);font-size:calc(.72rem * var(--flowio-font-scale,1.32))}
    .block-line strong{font-size:calc(.9rem * var(--flowio-font-scale,1.32));font-variant-numeric:tabular-nums}
    .arrow{width:1em;color:var(--primary-color);font-weight:700}
    .speed-panel{padding:14px;border:1px solid var(--divider-color);border-radius:13px}
    .speed-heading,.speed-limits{display:flex;justify-content:space-between;gap:10px;align-items:center}
    .speed-heading strong{font-variant-numeric:tabular-nums}
    .speed-input{display:flex;align-items:center;gap:10px;margin-top:18px}
    .speed-input input{width:100%;flex:1;accent-color:var(--primary-color);cursor:pointer;min-width:0}
    .speed-input input:disabled{cursor:default;opacity:.5}
    .speed-limits{font-size:calc(.7rem * var(--flowio-font-scale,1.32));color:var(--secondary-text-color);margin:8px 43px 0}
    .presets{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:8px}
    .preset{display:flex;flex-direction:column;align-items:center;gap:4px;border:1px solid var(--divider-color);border-radius:12px;padding:10px 5px;background:transparent;color:inherit;font:inherit;cursor:pointer;overflow-wrap:anywhere}
    .preset ha-icon{color:var(--primary-color)}
    .preset span{font-size:calc(.67rem * var(--flowio-font-scale,1.32));font-variant-numeric:tabular-nums}
    .preset[aria-pressed=true]{border-color:var(--primary-color);background:color-mix(in srgb,var(--primary-color) 10%,transparent)}
    .preset:disabled{opacity:.45;cursor:default}
    .error,.notice{margin:0;font-size:calc(.76rem * var(--flowio-font-scale,1.32));line-height:1.4}
    .error{color:var(--error-color)}.notice{color:var(--secondary-text-color)}
    @container(min-width:480px){.indicator span{display:block}}
    @container(max-width:370px){.readings{grid-template-columns:minmax(0,1fr)}.presets{gap:4px}.body{padding:12px}.header{padding:12px}}
    @media(prefers-reduced-motion:reduce){*{transition:none!important}}
  `;
}
abstract class FlowioSerialCardEditor extends LitElement {
  readonly instanceList = new EditorInstances(this, () => this.hass, () => this.config);

  static properties = { hass: { attribute: false }, config: { state: true }, error: { state: true } };
  declare hass?: Hass;
  protected abstract readonly kind: SerialCardKind;
  private config?: SerialDeviceCardConfig;
  private error = '';
  setConfig(input: unknown) {
    this.config = normalizeSerialDeviceConfig(input, this.kind); this.error = '';
  }
  private changed(event: CustomEvent) {
    event.stopPropagation();
    try {
      this.config = normalizeSerialDeviceConfig(event.detail.value, this.kind);
      this.error = '';
      this.dispatchEvent(new CustomEvent('config-changed', {
        detail: { config: this.config }, bubbles: true, composed: true
      }));
    } catch (e) {
      this.error = e instanceof Error ? e.message : 'Configuration invalide';
    }
  }
  render() {
    if (!this.config || !this.hass) return nothing;
    const numberSelector = (min: number, max: number) =>
      ({ number: { min, max, mode: 'box', step: 1 } });
    const schema = [
      { name: 'title', selector: { text: {} } },
      controllerField(this.instanceList.list), designField,
      { name: 'device_slot', selector: numberSelector(0, 15) },
      { name: 'show_switch', selector: { boolean: {} } },
      { name: 'power_entity', selector: { text: {} } },
      { name: 'setpoint_entity', selector: { text: {} } },
      ...(this.kind === 'aquagem' ? [
        { name: 'eco_rpm', selector: numberSelector(1, 65535) },
        { name: 'normal_rpm', selector: numberSelector(1, 65535) },
        { name: 'boost_rpm', selector: numberSelector(1, 65535) },
        { name: 'speed_step', selector: numberSelector(1, 1000) },
        { name: 'eco_percent', selector: numberSelector(1, 100) },
        { name: 'normal_percent', selector: numberSelector(1, 100) },
        { name: 'boost_percent', selector: numberSelector(1, 100) }
      ] : [])
    ];
    const labels: Record<string, string> = {
      title: 'Titre', controller: 'Instance Flow.io', design: 'Design',
      device_slot: 'Slot PoolDevice (0 à 15)',
      show_switch: 'Afficher l’interrupteur marche / arrêt',
      power_entity: 'Entité switch marche/arrêt',
      setpoint_entity: 'Entité number consigne',
      eco_rpm: 'Vitesse Éco (tr/min)',
      normal_rpm: 'Vitesse Normal (tr/min)',
      boost_rpm: 'Vitesse Boost (tr/min)',
      speed_step: 'Pas de réglage de la vitesse (tr/min)',
      eco_percent: 'Vitesse Éco (pompe en %)',
      normal_percent: 'Vitesse Normal (pompe en %)',
      boost_percent: 'Vitesse Boost (pompe en %)'
    };
    return html`<p>Les commandes passent par Home Assistant. Les sécurités et les limites restent dans Flow.io.</p>
      ${this.error ? html`<p role="alert">${this.error}</p>` : nothing}
      <ha-form .hass=${this.hass} .data=${this.config} .schema=${schema}
        .computeLabel=${(field: { name: string }) => labels[field.name] ?? field.name}
        @value-changed=${this.changed}></ha-form>`;
  }
  static styles = css`:host{display:block}p{line-height:1.4;color:var(--secondary-text-color)}p[role=alert]{color:var(--error-color)}`;
}
class FlowioPolytropicCard extends FlowioSerialDeviceCard {
  protected readonly kind: SerialCardKind = 'polytropic';
  static getConfigElement() { return document.createElement('flowio-polytropic-card-editor'); }
  static getStubConfig() { return normalizeSerialDeviceConfig({}, 'polytropic'); }
}
class FlowioAquagemCard extends FlowioSerialDeviceCard {
  protected readonly kind: SerialCardKind = 'aquagem';
  static getConfigElement() { return document.createElement('flowio-aquagem-card-editor'); }
  static getStubConfig() { return normalizeSerialDeviceConfig({}, 'aquagem'); }
}
class FlowioPolytropicCardEditor extends FlowioSerialCardEditor {
  protected readonly kind: SerialCardKind = 'polytropic';
}
class FlowioAquagemCardEditor extends FlowioSerialCardEditor {
  protected readonly kind: SerialCardKind = 'aquagem';
}
if (!customElements.get('flowio-polytropic-card'))
  customElements.define('flowio-polytropic-card', FlowioPolytropicCard);
if (!customElements.get('flowio-aquagem-card'))
  customElements.define('flowio-aquagem-card', FlowioAquagemCard);
if (!customElements.get('flowio-polytropic-card-editor'))
  customElements.define('flowio-polytropic-card-editor', FlowioPolytropicCardEditor);
if (!customElements.get('flowio-aquagem-card-editor'))
  customElements.define('flowio-aquagem-card-editor', FlowioAquagemCardEditor);
