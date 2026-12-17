import { entityFor } from './instance-registry';
import { LitElement, html, css, nothing } from 'lit';
import { ensureHaElements } from './ha-controls';
import type { Hass } from './model';

/** Évaluation globale des alarmes : interrupteur natif Home Assistant exposé par le firmware (alm_enabled). */
class FlowioMaintenanceAlarms extends LitElement {
  static properties = { hass: { attribute: false }, active: { type: Boolean }, prefix: { type: String }, disabled: { type: Boolean }, pending: { state: true }, ready: { state: true }, uiError: { state: true } };
  declare hass?: Hass;
  active = false;
  prefix = '';
  disabled = false;
  private pending = false;
  private ready = false;
  private uiError = '';
  private uiGeneration = 0;

  private get entityId() { return entityFor(this.prefix, 'switch', 'alm_enabled'); }
  private get enabled(): boolean | undefined {
    const value = this.hass?.states[this.entityId]?.state;
    return value === 'on' ? true : value === 'off' ? false : undefined;
  }

  connectedCallback() {
    super.connectedCallback();
    const token = ++this.uiGeneration;
    void ensureHaElements(['ha-switch', 'ha-alert']).then(() => {
      if (this.isConnected && token === this.uiGeneration) this.ready = true;
    }).catch(() => {
      if (this.isConnected && token === this.uiGeneration) this.uiError = 'Contrôles Home Assistant indisponibles. Recharger le tableau de bord.';
    });
  }

  disconnectedCallback() {
    super.disconnectedCallback();
    this.uiGeneration++;
    this.ready = false;
  }

  private commandable() {
    return this.isConnected && this.active && this.ready && !this.disabled && !this.pending &&
      !!this.prefix && this.enabled !== undefined;
  }

  private notifyBusy(busy: boolean) {
    this.dispatchEvent(new CustomEvent('maintenance-busy', { detail: { busy }, bubbles: true, composed: true }));
  }

  private async toggle(event: Event) {
    event.stopPropagation();
    const control = event.currentTarget as HTMLElement & { checked: boolean };
    const wanted = control.checked;
    control.checked = this.enabled === true;
    if (!this.commandable() || wanted === this.enabled) return;
    const question = wanted
      ? 'Réactiver l’évaluation globale des alarmes ?'
      : 'Suspendre l’évaluation globale des alarmes ? Cette configuration n’acquitte pas les alarmes existantes et ne garantit pas la levée des interlocks. Réactiver les alarmes après maintenance.';
    if (!window.confirm(question)) return;
    const hass = this.hass, entityId = this.entityId;
    if (!hass || !this.commandable() || entityId !== this.entityId) return;
    this.pending = true;
    this.uiError = '';
    this.notifyBusy(true);
    try {
      await hass.callService('switch', wanted ? 'turn_on' : 'turn_off', { entity_id: entityId });
    } catch (error) {
      this.uiError = error instanceof Error ? error.message : 'Commande refusée par Home Assistant.';
    } finally {
      this.pending = false;
      this.notifyBusy(false);
    }
  }

  render() {
    const enabled = this.enabled, present = !!this.hass?.states[this.entityId];
    const label = enabled === undefined ? 'État inconnu' : enabled ? 'Évaluation activée' : 'Évaluation désactivée';
    return html`
      <p class=note>Commande globale du moteur d’alarmes. La désactivation suspend son évaluation ; elle n’acquitte pas les alarmes mémorisées.</p>
      ${present ? nothing : html`<ha-alert alert-type=warning>Entité d’évaluation des alarmes introuvable pour cette instance. Le forçage reste disponible.</ha-alert>`}
      <div class=alarm-control>
        <div><span>Évaluation des alarmes</span><small role=status>${label}${this.pending ? ' · confirmation en attente' : ''}</small></div>
        <ha-switch data-alarm-enabled .checked=${enabled === true} .accessibleLabel=${'Évaluation des alarmes'} aria-label="Évaluation des alarmes"
          .disabled=${!this.commandable()} @change=${this.toggle}></ha-switch>
      </div>
      ${enabled === false ? html`<ha-alert alert-type=warning>L’évaluation des alarmes est désactivée. Penser à la réactiver après maintenance.</ha-alert>` : nothing}
      ${this.uiError ? html`<ha-alert alert-type=error>${this.uiError}</ha-alert>` : nothing}`;
  }

  static styles = css`:host{display:grid;gap:12px;min-width:0}.note{margin:0;font-size:calc(.72rem * var(--flowio-font-scale, 1.32));line-height:1.5;color:var(--secondary-text-color)}code{overflow-wrap:anywhere}.alarm-control{display:flex;align-items:center;justify-content:space-between;gap:16px;padding:12px;border:1px solid var(--divider-color);border-radius:11px;background:var(--secondary-background-color)}.alarm-control>div{display:grid;gap:4px;min-width:0}.alarm-control span{font-size:calc(.82rem * var(--flowio-font-scale, 1.32));font-weight:600}.alarm-control small{font-size:calc(.68rem * var(--flowio-font-scale, 1.32));color:var(--secondary-text-color)}ha-switch{flex-shrink:0}ha-button{justify-self:start}ha-alert{font-size:calc(.74rem * var(--flowio-font-scale, 1.32))}`;
}

if (!customElements.get('flowio-maintenance-alarms')) customElements.define('flowio-maintenance-alarms', FlowioMaintenanceAlarms);
