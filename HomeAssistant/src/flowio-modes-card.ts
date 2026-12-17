import { LitElement, html, css, nothing } from 'lit';
import { designClass, designField } from './design';
import { modeChoices, normalizeModesConfig, type ModesConfig } from './modes-card-model';
import { EditorInstances, InstanceController, controllerField } from './instance';
import { entityFor } from './instance-registry';
import type { Hass } from './model';

/** Mode de fonctionnement du bassin : un seul choix parmi Auto, Manuel, Hiver (select firmware `pl_operating_mode`). */
const MODES: Record<string, { label: string; icon: string }> = {
  Auto: { label: 'Auto', icon: 'mdi:calendar-clock' },
  Manu: { label: 'Manuel', icon: 'mdi:hand-back-right-outline' },
  Hiver: { label: 'Hiver', icon: 'mdi:snowflake' }
};

class FlowioModesCard extends LitElement {
  readonly instanceResolver = new InstanceController(this, () => this.hass, () => this.config);
  static properties = { hass: { attribute: false }, config: { state: true }, busy: { state: true }, error: { state: true } };
  declare hass?: Hass;
  private config?: ModesConfig;
  private busy = false;
  private error = '';

  static getConfigElement() { return document.createElement('flowio-modes-card-editor'); }
  static getStubConfig() { return normalizeModesConfig({}); }
  setConfig(input: unknown) { this.config = normalizeModesConfig(input); this.error = ''; }
  getCardSize() { return 2; }

  private async choose(entityId: string, option: string) {
    if (!this.hass || this.busy) return;
    this.busy = true; this.error = '';
    try {
      await this.hass.callService('select', 'select_option', { entity_id: entityId, option });
    } catch (error) {
      this.error = error instanceof Error ? error.message : 'Changement de mode impossible';
    } finally {
      this.busy = false;
    }
  }

  render() {
    const config = this.config, hass = this.hass;
    if (!config || !hass) return html`<ha-card><div class=body>En attente de Home Assistant…</div></ha-card>`;
    const entityId = entityFor(config.instance, 'select', 'pl_operating_mode'), state = hass.states[entityId];
    const current = state && !['unknown', 'unavailable', ''].includes(state.state) ? state.state : undefined;
    const choices = modeChoices(state?.attributes.options);
    return html`<ha-card class=${designClass(this.config)}><div class=body>
      <h3>${config.title}</h3>
      ${!state ? html`<p class=message>Entité « Pool Operating Mode » absente : vérifier l’instance Flow.io.</p>` : nothing}
      <div class=modes role=group aria-label=${config.title}>
        ${choices.map(mode => html`<button type=button class="mode ${mode === current ? 'active' : ''}" aria-pressed=${mode === current ? 'true' : 'false'}
          ?disabled=${this.busy || current === undefined} @click=${() => this.choose(entityId, mode)}>
          <ha-icon .icon=${MODES[mode]?.icon ?? 'mdi:cog-outline'} aria-hidden=true></ha-icon><span>${MODES[mode]?.label ?? mode}</span>
        </button>`)}
      </div>
      ${this.error ? html`<p class=error role=alert>${this.error}</p>` : nothing}
    </div></ha-card>`;
  }

  static styles = css`
    :host{display:block;container-type:inline-size;color:var(--primary-text-color);font-family:var(--ha-font-family-body,inherit)}
    ha-card{overflow:hidden}
    .body{padding:16px;display:flex;flex-direction:column;gap:12px}
    h3{margin:0;font-size:calc(1.05rem * var(--flowio-font-scale, 1.32));font-weight:650}
    .modes{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:10px}
    .mode{display:flex;flex-direction:column;align-items:center;gap:6px;padding:14px 8px;font:inherit;font-weight:600;color:inherit;cursor:pointer;
      background:var(--secondary-background-color);border:1px solid var(--divider-color);border-radius:14px}
    .mode ha-icon{--mdc-icon-size:26px;color:var(--secondary-text-color)}
    .mode.active{border-color:var(--primary-color);background:color-mix(in srgb,var(--primary-color) 16%,transparent)}
    .mode.active ha-icon{color:var(--primary-color)}
    .mode:disabled{cursor:default;opacity:.6}
    .message,.error{margin:0;font-size:.85rem;color:var(--secondary-text-color)}
    .error{color:var(--error-color)}
  `;
}

class FlowioModesCardEditor extends LitElement {
  readonly instanceList = new EditorInstances(this, () => this.hass, () => this.config);
  static properties = { hass: { attribute: false }, config: { state: true }, error: { state: true } };
  declare hass?: Hass;
  private config?: ModesConfig;
  private error = '';

  setConfig(input: unknown) { this.config = normalizeModesConfig(input); this.error = ''; }

  private changed(event: CustomEvent) {
    event.stopPropagation();
    try {
      const config = normalizeModesConfig({ ...(event.detail?.value ?? {}) });
      this.config = config; this.error = '';
      this.dispatchEvent(new CustomEvent('config-changed', { detail: { config }, bubbles: true, composed: true }));
    } catch (error) {
      this.error = error instanceof Error ? error.message : 'Configuration invalide';
    }
  }

  render() {
    if (!this.config || !this.hass) return nothing;
    const schema = [{ name: 'title', selector: { text: {} } }, controllerField(this.instanceList.list), designField];
    const labels: Record<string, string> = { title: 'Titre', controller: 'Instance Flow.io', design: 'Design' };
    return html`${this.error ? html`<p role=alert>${this.error}</p>` : nothing}<p>Choix du mode de fonctionnement : Auto, Manuel ou Hiver (entité Flow.io « Pool Operating Mode »).</p><ha-form .hass=${this.hass} .data=${this.config} .schema=${schema} .computeLabel=${(field: { name: string }) => labels[field.name] ?? field.name} @value-changed=${this.changed}></ha-form>`;
  }

  static styles = css`:host{display:block}p[role=alert]{color:var(--error-color)}`;
}

if (!customElements.get('flowio-modes-card')) customElements.define('flowio-modes-card', FlowioModesCard);
if (!customElements.get('flowio-modes-card-editor')) customElements.define('flowio-modes-card-editor', FlowioModesCardEditor);
const registry = window as Window & { customCards?: Array<Record<string, unknown>> };
registry.customCards ??= [];
if (!registry.customCards.some(card => card.type === 'flowio-modes-card')) {
  registry.customCards.push({ type: 'flowio-modes-card', name: 'Flow.io Modes', description: 'Mode de fonctionnement : Auto, Manuel ou Hiver.', preview: true });
}
