import { LitElement, html, css, nothing } from 'lit';
import './flowio-card';
import { designField, applyDesignStyles } from './design';
import { EditorInstances, controllerField } from './instance';
import {
  GROUP_LABELS, SECTIONS, SECTION_TYPES, SEPARATOR_STYLES, normalizeUnifiedConfig, sectionIcon, childConfig, serializeUnifiedConfig,
  type CardSection, type SectionGroup, type SectionType, type UnifiedConfig, type UnifiedSection
} from './unified-model';
import type { Hass } from './model';

type ConfigEditor = HTMLElement & { hass?: Hass; setConfig?: (config: unknown) => void };

const GENERAL_LABELS: Record<string, string> = { title: 'Titre', controller: 'Instance Flow.io', design: 'Design', columns: 'Nombre de colonnes' };
const COLUMN_OPTIONS = [
  { value: '0', label: 'Automatique' }, { value: '1', label: '1 colonne' }, { value: '2', label: '2 colonnes' },
  { value: '3', label: '3 colonnes' }, { value: '4', label: '4 colonnes' }
];
const STYLE_LABELS: Record<string, string> = { solid: 'Trait plein', dashed: 'Pointillé', space: 'Espace vide' };

/** Éditeur de la carte unique : réglages généraux, liste ordonnée des sections (options de chaque carte réutilisée) et aperçu intégré. */
export class FlowioCardEditor extends LitElement {
  readonly instanceList = new EditorInstances(this, () => this.hass, () => this.config);
  static properties = { hass: { attribute: false }, config: { state: true }, error: { state: true }, open: { state: true } };
  declare hass?: Hass;
  declare config?: UnifiedConfig;
  declare error?: string;
  declare open?: number;
  private readonly editors = new Map<string, ConfigEditor>();

  setConfig(input: unknown) {
    try { this.config = normalizeUnifiedConfig(input); this.error = undefined; }
    catch (error) { this.error = error instanceof Error ? error.message : 'Configuration invalide'; }
  }

  /** La présélection d'instance (EditorInstances) émet la configuration interne : on la remet au format YAML (avec `type`). */
  private toYaml(event: Event) {
    const detail = (event as CustomEvent<{ config?: Record<string, unknown> }>).detail;
    if (!detail?.config || detail.config.type === 'custom:flowio-card') return;
    try { const next = normalizeUnifiedConfig(detail.config); this.config = next; detail.config = serializeUnifiedConfig(next); } catch { /* configuration invalide : laissée telle quelle */ }
  }

  /** Réécrit avant tout écouteur (celui de Home Assistant s'exécute avant ceux ajoutés après sa création). */
  dispatchEvent(event: Event): boolean { if (event.type === 'config-changed') this.toYaml(event); return super.dispatchEvent(event); }

  connectedCallback() { super.connectedCallback(); applyDesignStyles(this.renderRoot); }

  private commit(config: UnifiedConfig) {
    this.config = config;
    this.dispatchEvent(new CustomEvent('config-changed', { detail: { config: serializeUnifiedConfig(config) }, bubbles: true, composed: true }));
  }

  private patchSection(index: number, patch: Partial<UnifiedSection>) {
    const config = this.config!;
    this.commit({ ...config, sections: config.sections.map((section, i) => i === index ? { ...section, ...patch } as UnifiedSection : section) });
  }

  private move(index: number, delta: number) {
    const config = this.config!, target = index + delta;
    if (target < 0 || target >= config.sections.length) return;
    const sections = [...config.sections];
    [sections[index], sections[target]] = [sections[target], sections[index]];
    this.editors.clear();
    this.open = this.open === index ? target : this.open === target ? index : this.open;
    this.commit({ ...config, sections });
  }

  private removeSection(index: number) {
    const config = this.config!;
    this.editors.clear();
    this.open = undefined;
    this.commit({ ...config, sections: config.sections.filter((_, i) => i !== index) });
  }

  private add(section: UnifiedSection) {
    const config = this.config!;
    this.open = config.sections.length;
    this.commit({ ...config, sections: [...config.sections, section] });
  }

  private general(event: CustomEvent) {
    event.stopPropagation();
    const value = event.detail?.value ?? {};
    try {
      const next = normalizeUnifiedConfig({ ...this.config, ...value, columns: Number(value.columns ?? this.config!.columns), controller: value.controller || undefined });
      this.error = undefined;
      this.commit(next);
    } catch (error) { this.error = error instanceof Error ? error.message : 'Configuration invalide'; }
  }

  /** Éditeur propre à la carte réutilisée : créé une fois par section dépliée, ses changements alimentent `section.config`. */
  private cardEditor(index: number, section: CardSection): ConfigEditor | undefined {
    const key = `${index}:${section.type}`;
    let editor = this.editors.get(key);
    if (!editor) {
      const constructor = customElements.get(SECTIONS[section.type].tag) as unknown as { getConfigElement?: () => ConfigEditor } | undefined;
      editor = constructor?.getConfigElement?.();
      if (!editor) return undefined;
      editor.addEventListener('config-changed', (event: Event) => {
        event.stopPropagation();
        const detail = (event as CustomEvent).detail?.config as Record<string, unknown> | undefined;
        if (!detail) return;
        const { design: _design, controller: _controller, instance: _instance, ...rest } = detail;
        this.patchSection(index, { config: rest });
      });
      this.editors.set(key, editor);
    }
    try { editor.setConfig?.(childConfig(this.config!, section)); } catch { /* configuration de section invalide : l'éditeur de la section l'affichera */ }
    editor.hass = this.hass;
    return editor;
  }

  private sectionRow(section: UnifiedSection, index: number) {
    const expanded = this.open === index, label = section.type === 'separator' ? 'Séparateur' : SECTIONS[section.type].label;
    return html`<li class=${expanded ? 'row open' : 'row'} data-enabled=${section.enabled ? 'true' : 'false'}>
      <div class=row-head>
        <label class=check><input type=checkbox .checked=${section.enabled} @change=${(e: Event) => this.patchSection(index, { enabled: (e.target as HTMLInputElement).checked })} aria-label=${`Afficher ${label}`}></label>
        <button type=button class=name @click=${() => { this.open = expanded ? undefined : index; }} aria-expanded=${expanded}>
          <ha-icon .icon=${sectionIcon(section)} aria-hidden=true></ha-icon><span>${section.title || label}</span>${section.title ? html`<small>${label}</small>` : nothing}
        </button>
        <button type=button class=tool title="Monter" aria-label="Monter" ?disabled=${index === 0} @click=${() => this.move(index, -1)}><ha-icon icon=mdi:arrow-up aria-hidden=true></ha-icon></button>
        <button type=button class=tool title="Descendre" aria-label="Descendre" ?disabled=${index === this.config!.sections.length - 1} @click=${() => this.move(index, 1)}><ha-icon icon=mdi:arrow-down aria-hidden=true></ha-icon></button>
        <button type=button class=tool title="Supprimer" aria-label="Supprimer" @click=${() => this.removeSection(index)}><ha-icon icon=mdi:delete-outline aria-hidden=true></ha-icon></button>
      </div>
      ${expanded ? html`<div class=row-body>${this.sectionOptions(section, index)}</div>` : nothing}
    </li>`;
  }

  private sectionOptions(section: UnifiedSection, index: number) {
    const schema = [
      { name: 'title', selector: { text: {} } },
      { name: 'icon', selector: { icon: {} } },
      ...(section.type === 'separator' ? [{ name: 'style', selector: { select: { mode: 'dropdown', options: SEPARATOR_STYLES.map(value => ({ value, label: STYLE_LABELS[value] })) } } }] : [])
    ];
    const labels: Record<string, string> = { title: 'Titre (affiché au-dessus de la section)', icon: 'Icône', style: 'Style' };
    const form = html`<ha-form .hass=${this.hass} .data=${{ title: section.title ?? '', icon: section.icon ?? '' }} .schema=${schema}
      .computeLabel=${(item: { name: string }) => labels[item.name] ?? item.name}
      @value-changed=${(event: CustomEvent) => { event.stopPropagation(); const v = event.detail?.value ?? {}; this.patchSection(index, { title: v.title || undefined, icon: v.icon || undefined, ...(section.type === 'separator' ? { style: v.style ?? section.style } : {}) } as Partial<UnifiedSection>); }}></ha-form>`;
    if (section.type === 'separator') return form;
    return html`${form}<div class=card-options>${this.cardEditor(index, section) ?? nothing}</div>`;
  }

  private addGroups() {
    const groups = Object.keys(GROUP_LABELS) as SectionGroup[];
    return html`<div class=add>
      <h3>Ajouter</h3>
      ${groups.map(group => html`<details><summary><ha-icon .icon=${GROUP_LABELS[group].icon} aria-hidden=true></ha-icon>${GROUP_LABELS[group].label}</summary>
        <div class=choices>${SECTION_TYPES.filter(type => SECTIONS[type].group === group).map(type => html`<button type=button class=choice @click=${() => this.add({ type, enabled: true, config: {} })}><ha-icon .icon=${SECTIONS[type].icon} aria-hidden=true></ha-icon>${SECTIONS[type].label}</button>`)}</div></details>`)}
      <button type=button class=choice @click=${() => this.add({ type: 'separator', enabled: true, style: 'solid' })}><ha-icon icon=mdi:minus aria-hidden=true></ha-icon>Séparateur</button>
    </div>`;
  }

  render() {
    const config = this.config, hass = this.hass;
    if (!config || !hass) return html`${this.error ? html`<p role=alert>${this.error}</p>` : nothing}`;
    const schema = [
      { name: 'title', selector: { text: {} } },
      controllerField(this.instanceList.list),
      designField,
      { name: 'columns', selector: { select: { mode: 'dropdown', options: COLUMN_OPTIONS } } }
    ];
    const data = { ...config, columns: String(config.columns) };
    return html`<div class=layout>
      <div class=settings>
        ${this.error ? html`<p role=alert>${this.error}</p>` : nothing}
        <ha-form .hass=${hass} .data=${data} .schema=${schema} .computeLabel=${(item: { name: string }) => GENERAL_LABELS[item.name] ?? item.name} @value-changed=${this.general}></ha-form>
        <h3>Sections</h3>
        ${config.sections.length ? html`<ul class=rows>${config.sections.map((section, index) => this.sectionRow(section, index))}</ul>` : html`<p class=hint>Aucune section : en ajouter une ci-dessous.</p>`}
        ${this.addGroups()}
      </div>
      <div class=preview><h3>Aperçu</h3>${this.preview()}</div>
    </div>`;
  }

  private preview() {
    const card = document.createElement('flowio-card') as HTMLElement & { hass?: Hass; setConfig?: (c: unknown) => void };
    try { card.setConfig?.(serializeUnifiedConfig(this.config!)); } catch { return nothing; }
    card.hass = this.hass;
    return card;
  }

  static styles = css`
    :host{display:block}
    .layout{display:grid;gap:16px;grid-template-columns:minmax(0,1fr)}
    @media(min-width:900px){.layout{grid-template-columns:minmax(0,1fr) minmax(0,1fr);align-items:start}.preview{position:sticky;top:0}}
    h3{margin:16px 0 8px;font-size:1rem}
    .rows{list-style:none;margin:0;padding:0;display:flex;flex-direction:column;gap:6px}
    .row{border:1px solid var(--divider-color);border-radius:10px;background:var(--card-background-color)}
    .row[data-enabled=false] .name{opacity:.55}
    .row-head{display:flex;align-items:center;gap:2px;padding:4px 6px}
    .check{display:flex;padding:0 6px}.check input{width:18px;height:18px}
    .name{flex:1;min-width:0;display:flex;align-items:center;gap:8px;padding:8px 6px;border:0;background:none;color:inherit;font:inherit;text-align:left;cursor:pointer}
    .name small{color:var(--secondary-text-color);margin-left:auto;white-space:nowrap}
    .tool{display:inline-flex;align-items:center;justify-content:center;width:36px;height:36px;border:0;border-radius:50%;background:none;color:var(--secondary-text-color);cursor:pointer}
    .tool:disabled{opacity:.3;cursor:default}
    .row-body{padding:4px 12px 12px;border-top:1px solid var(--divider-color)}
    .add details{border:1px solid var(--divider-color);border-radius:10px;margin-bottom:6px;padding:0 10px}
    .add summary{cursor:pointer;display:flex;align-items:center;gap:8px;padding:10px 0}
    .choices{display:flex;flex-wrap:wrap;gap:6px;padding:0 0 10px}
    .choice{display:inline-flex;align-items:center;gap:6px;padding:6px 10px;border:1px solid var(--divider-color);border-radius:999px;background:none;color:inherit;font:inherit;cursor:pointer}
    p[role=alert]{color:var(--error-color)}.hint{color:var(--secondary-text-color)}
  `;
}

if (!customElements.get('flowio-card-editor')) customElements.define('flowio-card-editor', FlowioCardEditor);
export type { SectionType };
