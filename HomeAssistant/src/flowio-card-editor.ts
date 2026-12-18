import { LitElement, html, css, nothing } from 'lit';
import './flowio-card';
import { designField, applyDesignStyles } from './design';
import { EditorInstances, controllerField } from './instance';
import {
  GROUP_LABELS, SECTIONS, SECTION_TYPES, SEPARATOR_STYLES, DISPLAYS, DISPLAY_LABELS, normalizeUnifiedConfig, sectionIcon, sectionLabel, childConfig, serializeUnifiedConfig, isCard, isElement,
  type CardSection, type ElementSection, type SectionGroup, type SectionType, type UnifiedConfig, type UnifiedSection
} from './unified-model';
import { instanceEntities, uniqueIdHasSuffix, type RegistryEntity } from './instance-registry';
import type { Hass } from './model';

type EntityKind = 'outputs' | 'analog' | 'digital' | 'alarms' | 'values' | 'selects' | 'numbers';
/** Identités firmware (catalogue des valeurs et sorties du contrôleur). */
const OUTPUT_SUFFIXES = ['io_flt_pmp', 'io_ph_pmp', 'io_chl_pmp', 'io_chl_gen', 'io_wat_htr', 'io_robot', 'io_lights', 'io_fill_pmp'] as const;
const ANALOG_SUFFIXES = ['io_orp', 'io_ph', 'io_psi', 'io_spare', 'io_wat_tmp', 'io_air_tmp', 'io_current', 'io_voltage',
  ...Array.from({ length: 16 }, (_, index) => 'io_a' + String(index + 8).padStart(2, '0'))] as const;
/** Entrées numériques i00 à i15 : état (160 à 175), impulsions (32 à 47), fréquence (48 à 63), total converti (64 à 79) et débit converti (80 à 95). */
const DIGITAL_SUFFIXES = [...Array.from({ length: 64 }, (_, index) => 'data_' + (32 + index)),
  ...Array.from({ length: 16 }, (_, index) => 'data_' + (160 + index))] as readonly string[];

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
    const expanded = this.open === index, kindLabel = sectionLabel(section),
      label = isElement(section) && section.entity && !section.role ? this.entityName(section.entity) : kindLabel;
    return html`<li class=${expanded ? 'row open' : 'row'} data-enabled=${section.enabled ? 'true' : 'false'}>
      <div class=row-head>
        <label class=check><input type=checkbox .checked=${section.enabled} @change=${(e: Event) => this.patchSection(index, { enabled: (e.target as HTMLInputElement).checked })} aria-label=${`Afficher ${label}`}></label>
        <button type=button class=name @click=${() => { this.open = expanded ? undefined : index; }} aria-expanded=${expanded}>
          <ha-icon .icon=${sectionIcon(section)} aria-hidden=true></ha-icon><span>${section.title || label}</span>${section.title || label !== kindLabel ? html`<small>${kindLabel}</small>` : nothing}
        </button>
        <button type=button class=tool title="Monter" aria-label="Monter" ?disabled=${index === 0} @click=${() => this.move(index, -1)}><ha-icon icon=mdi:arrow-up aria-hidden=true></ha-icon></button>
        <button type=button class=tool title="Descendre" aria-label="Descendre" ?disabled=${index === this.config!.sections.length - 1} @click=${() => this.move(index, 1)}><ha-icon icon=mdi:arrow-down aria-hidden=true></ha-icon></button>
        <button type=button class=tool title="Supprimer" aria-label="Supprimer" @click=${() => this.removeSection(index)}><ha-icon icon=mdi:delete-outline aria-hidden=true></ha-icon></button>
      </div>
      ${expanded ? html`<div class=row-body>${this.sectionOptions(section, index)}</div>` : nothing}
    </li>`;
  }

  private sectionOptions(section: UnifiedSection, index: number) {
    const element = isElement(section);
    const entityDomains: Record<string, string[] | undefined> = { sensor: ['sensor'], switch: ['switch'], binary: ['binary_sensor'], select: ['select'], number: ['number'] };
    const entityFilter = entityDomains[section.type];
    const schema = [
      ...(section.type === 'logo' ? [] : [{ name: 'title', selector: { text: {} } }, { name: 'icon', selector: { icon: {} } }]),
      ...(element ? [{ name: 'display', selector: { select: { mode: 'dropdown', options: DISPLAYS[section.type].map(value => ({ value, label: DISPLAY_LABELS[value] })) } } }] : []),
      ...(element && section.type !== 'measure' && section.type !== 'meter' ? [{ name: 'entity', selector: { entity: { filter: [{ ...(entityFilter ? { domain: entityFilter } : {}), ...(this.config?.controller ? { device_id: this.config.controller } : {}) }] } } }] : []),
      ...(section.type === 'separator' ? [{ name: 'style', selector: { select: { mode: 'dropdown', options: SEPARATOR_STYLES.map(value => ({ value, label: STYLE_LABELS[value] })) } } }] : [])
    ];
    const labels: Record<string, string> = { title: element ? 'Nom affiché' : section.type === 'separator' ? 'Titre du séparateur' : 'Titre (affiché au-dessus de la section)', icon: 'Icône', style: 'Style', display: 'Affichage', entity: 'Entité' };
    const data = { title: section.title ?? '', icon: section.icon ?? '', ...(element ? { display: section.display, entity: section.entity ?? '' } : {}), ...(section.type === 'separator' ? { style: section.style } : {}) };
    const form = html`<ha-form .hass=${this.hass} .data=${data} .schema=${schema}
      .computeLabel=${(item: { name: string }) => labels[item.name] ?? item.name}
      @value-changed=${(event: CustomEvent) => {
        event.stopPropagation();
        const v = event.detail?.value ?? {};
        this.patchSection(index, { title: v.title || undefined, icon: v.icon || undefined, ...(element ? { display: v.display ?? section.display, entity: v.entity || undefined } : {}), ...(section.type === 'separator' ? { style: v.style ?? section.style } : {}) } as Partial<UnifiedSection>);
      }}></ha-form>`;
    if (!isCard(section)) return form;
    return html`${form}<div class=card-options>${this.cardEditor(index, section) ?? nothing}</div>`;
  }

  /** Ajoute d'un coup les éléments de l'instance qui correspondent (sorties, entrées, alarmes…). */
  private addMany(sections: ElementSection[]) {
    if (!sections.length) { this.error = 'Aucune entité correspondante trouvée sur cette instance.'; return; }
    this.error = undefined;
    const config = this.config!;
    this.open = undefined;
    this.commit({ ...config, sections: [...config.sections, ...sections] });
  }

  private get instance(): string { return this.config?.controller || this.instanceList.list?.[0]?.deviceId || ''; }

  /** Entités de l'instance d'une famille, triées par identifiant (sorties, entrées, alarmes, valeurs, choix, réglages). */
  private entitiesOf(kind: EntityKind): RegistryEntity[] {
    const matching = (domains: string[], accepts?: (uniqueId: string) => boolean) => instanceEntities(this.instance)
      .filter(entity => domains.some(domain => entity.entity_id.startsWith(domain + '.')) && (!accepts || accepts(entity.unique_id ?? '')))
      .sort((a, b) => a.entity_id.localeCompare(b.entity_id));
    const anyOf = (suffixes: readonly string[]) => (uniqueId: string) => suffixes.some(suffix => uniqueIdHasSuffix(uniqueId, suffix));
    switch (kind) {
      case 'outputs': return matching(['switch'], anyOf(OUTPUT_SUFFIXES));
      case 'analog': return matching(['sensor'], anyOf(ANALOG_SUFFIXES));
      case 'digital': return matching(['binary_sensor', 'sensor'], anyOf(DIGITAL_SUFFIXES));
      case 'alarms': return matching(['binary_sensor'], uniqueId => /(^|_)alm_(?!any_active)[a-z0-9_]+/.test(uniqueId));
      case 'values': return matching(['sensor']);
      case 'selects': return matching(['select']);
      default: return matching(['number']);
    }
  }

  private sectionFor(kind: EntityKind, entity: RegistryEntity): ElementSection {
    const binary = entity.entity_id.startsWith('binary_sensor.');
    const types: Record<EntityKind, ElementSection['type']> = {
      outputs: 'switch', analog: 'sensor', digital: binary ? 'binary' : 'value', alarms: 'binary',
      values: 'value', selects: 'select', numbers: 'number'
    };
    const type = types[kind];
    return { type, enabled: true, display: DISPLAYS[type][0], entity: entity.entity_id };
  }

  private bulk(kind: EntityKind): ElementSection[] {
    return this.entitiesOf(kind).map(entity => this.sectionFor(kind, entity));
  }

  /** Nom affiché d'une entité : nom HA (friendly_name), à défaut son identifiant. */
  private entityName(entityId: string): string {
    const name = this.hass?.states[entityId]?.attributes?.friendly_name;
    return typeof name === 'string' && name.trim() ? name.trim() : entityId;
  }

  private addGroups() {
    const element = (type: ElementSection['type'], extra: Partial<ElementSection> = {}): ElementSection => ({ type, enabled: true, display: DISPLAYS[type][0], ...extra });
    const measures: Array<[string, ElementSection['role']]> = [['Eau', 'water_temperature'], ['Air', 'air_temperature'], ['pH', 'ph'], ['ORP', 'orp'], ['Pression', 'pressure']];
    const choice = (label: string, icon: string, make: () => UnifiedSection) => html`<button type=button class=choice @click=${() => this.add(make())}><ha-icon .icon=${icon} aria-hidden=true></ha-icon>${label}</button>`;
    const many = (label: string, icon: string, kind: EntityKind) => html`<button type=button class="choice many" @click=${() => this.addMany(this.bulk(kind))}><ha-icon .icon=${icon} aria-hidden=true></ha-icon>${label}</button>`;
    const used = new Set(this.config!.sections.flatMap(section => isElement(section) && section.entity ? [section.entity] : []));
    const pick = (label: string, icon: string, kind: EntityKind) => {
      const entities = this.entitiesOf(kind);
      return html`<details class=picker><summary><ha-icon .icon=${icon} aria-hidden=true></ha-icon>${label} <small>${entities.length}</small></summary>
        <div class=choices>${entities.length ? entities.map(entity => html`<button type=button class=choice ?disabled=${used.has(entity.entity_id)} title=${entity.entity_id}
          @click=${() => this.add(this.sectionFor(kind, entity))}><ha-icon .icon=${icon} aria-hidden=true></ha-icon>${this.entityName(entity.entity_id)}</button>`)
          : html`<p class=hint>${kind === 'digital' || kind === 'analog' ? 'Aucune entité trouvée. Les entrées ne sont visibles dans Home Assistant que si leur diffusion est activée dans Flow.io (page « Diffusion des données »).' : 'Aucune entité sur cette instance.'}</p>`}</div></details>`;
    };
    const blocks = (group: SectionGroup) => SECTION_TYPES.filter(type => SECTIONS[type].group === group).map(type => choice(SECTIONS[type].label, SECTIONS[type].icon, () => ({ type, enabled: true, config: {} })));
    const details = (label: string, icon: string, content: unknown) => html`<details><summary><ha-icon .icon=${icon} aria-hidden=true></ha-icon>${label}</summary><div class=choices>${content}</div></details>`;
    const group = (id: SectionGroup, extra: unknown = nothing) => details(GROUP_LABELS[id].label, GROUP_LABELS[id].icon, html`${extra}${blocks(id)}`);
    return html`<div class=add>
      <h3>Ajouter</h3>
      ${group('pool', html`${choice('Logo Flow.io', 'mdi:image-outline', () => element('logo'))}${measures.map(([label, role]) => choice(label, sectionIcon(element('measure', { role })), () => element('measure', { role })))}`)}
      ${details('Entrées', 'mdi:import', html`${pick('Entrées analogiques', 'mdi:gauge-low', 'analog')}${pick('Entrées numériques', 'mdi:checkbox-marked-circle-outline', 'digital')}${choice('Compteur d’eau', 'mdi:counter', () => element('meter'))}${many('Toutes les entrées analogiques', 'mdi:playlist-plus', 'analog')}${many('Toutes les entrées numériques', 'mdi:playlist-plus', 'digital')}`)}
      ${group('equipment', html`${pick('Sorties', 'mdi:toggle-switch-outline', 'outputs')}${pick('Choix (liste)', 'mdi:form-select', 'selects')}${pick('Réglages (nombre)', 'mdi:numeric', 'numbers')}${many('Toutes les sorties', 'mdi:playlist-plus', 'outputs')}`)}
      ${group('serial')}
      ${group('alarms', many('Toutes les alarmes', 'mdi:playlist-plus', 'alarms'))}
      ${group('system', pick('Valeurs', 'mdi:text-box-outline', 'values'))}
      ${group('history')}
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
    return html`<div class=settings>
        ${this.error ? html`<p role=alert>${this.error}</p>` : nothing}
        <ha-form .hass=${hass} .data=${data} .schema=${schema} .computeLabel=${(item: { name: string }) => GENERAL_LABELS[item.name] ?? item.name} @value-changed=${this.general}></ha-form>
        <h3>Sections</h3>
        ${config.sections.length ? html`<ul class=rows>${config.sections.map((section, index) => this.sectionRow(section, index))}</ul>` : html`<p class=hint>Aucune section : en ajouter une ci-dessous.</p>`}
        ${this.addGroups()}
      </div>`;
  }

  static styles = css`
    :host{display:block}
    h3{margin:16px 0 8px;font-size:1rem}
    .rows{list-style:none;margin:0;padding:0;display:flex;flex-direction:column;gap:6px}
    .row{border:1px solid var(--divider-color);border-radius:10px;background:var(--card-background-color)}
    .row[data-enabled=false] .name{opacity:.55}
    .row-head{display:flex;align-items:center;gap:2px;padding:4px 6px}
    .check{flex:0 0 auto;display:flex;padding:0 6px}.check input{width:18px;height:18px}
    .name{flex:1;min-width:0;display:flex;align-items:center;gap:8px;padding:8px 6px;border:0;background:none;color:inherit;font:inherit;text-align:left;cursor:pointer}
    .name span{min-width:0;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
    .name small{color:var(--secondary-text-color);margin-left:auto;white-space:nowrap}
    .tool{flex:0 0 36px;display:inline-flex;align-items:center;justify-content:center;width:36px;height:36px;border:0;border-radius:50%;background:none;color:var(--secondary-text-color);cursor:pointer}
    .tool:disabled{opacity:.3;cursor:default}
    .row-body{padding:4px 12px 12px;border-top:1px solid var(--divider-color)}
    .add details{border:1px solid var(--divider-color);border-radius:10px;margin-bottom:6px;padding:0 10px}
    .add summary{cursor:pointer;display:flex;align-items:center;gap:8px;padding:10px 0}
    .choices{display:flex;flex-wrap:wrap;gap:6px;padding:0 0 10px}
    .choice{display:inline-flex;align-items:center;gap:6px;padding:6px 10px;border:1px solid var(--divider-color);border-radius:999px;background:none;color:inherit;font:inherit;cursor:pointer}
    .choice:disabled{opacity:.4;cursor:default}
    .picker{flex:1 0 100%}.picker summary small{opacity:.7}.picker .choices{padding-left:12px}
    p[role=alert]{color:var(--error-color)}.hint{color:var(--secondary-text-color)}
  `;
}

if (!customElements.get('flowio-card-editor')) customElements.define('flowio-card-editor', FlowioCardEditor);
export type { SectionType };
