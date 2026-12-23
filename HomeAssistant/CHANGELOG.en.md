# Changelog (English)

French version: [CHANGELOG.md](CHANGELOG.md).

## 2026.12.15 — port into the firmware repository

The Home Assistant cards now live in `HomeAssistant/` of this repository. The version follows the firmware version (`firmware_version` in `platformio.ini`); releases are published as `v<version>.<N>` (N auto-incremented).

### New cards
- `flowio-link-card`: Flow.io logo with an `http://<IP>` link to the controller web interface, opened in a new tab (IP taken from the firmware `wifi_ip` sensor).
- **Single `flowio-card`** replaces the 18 cards: selectable, orderable sections (gauges, pool, modes, system status, link, filtration, treatment, equipment, actuators, override, probes, Polytropic, AquaGem, alarms, alarm management, histories, graph), separators, per-section title and icon, number of columns (0 = auto, 1-4). The previous cards are no longer offered on their own: YAML configurations must be migrated to `sections:`.
- Individual elements in the single card: measurements, analog and digital inputs, outputs, values, choices, settings, Flow.io logo; bulk add of all outputs, inputs and alarms. New **Water meter** element (total and flow of input i01).
- New **Pool status** block (`pool_status`): overall state or active alarm name, and the Auto / Manual / Winter mode sentence with the filtration window, as on the web interface home page (no gauges).
- New **Pool synoptic** block: pool drawing with pH, ORP, water temperature, pressure, dosers and tanks, filtration pump, heat pump and water meter (each accessory can be toggled), plus Lights, Alerts, Robot and Settings buttons.
- Gauges: new shapes `three_quarter` and `value` (values only); pH and pressure are shown by default.
- `flowio-modes-card`: three buttons, Auto / Manual / Winter, driven by `select.<instance>_pl_operating_mode`.
- PAC Polytropic and AquaGem cards (RS485 devices), with animated pump/heat-pump artwork.
- Heat pump card: compact layout (status icons, real-temperature and setpoint dial, temperature blocks, collapsible details).
- AquaGem card: speed adjusts in 50 rpm steps (`speed_step` option).
- Heat pump card: operating mode selectable from a dropdown (with confirmation; Standby = stop).
- Element in "value" display: compact one-line tile (label left, value right).
- Heat pump and AquaGem cards: no confirmation prompt before commands (on/off, setpoint, mode, speed).
- Flow.io logo: light and dark variants (transparent background, theme-based by default); the link card now shows the wave only.
- Removed cards: Pool, Header, Modes, Equipment and Probes; their tests, screenshots and demo page are gone. README, YAML examples and guide rewritten for the single card.
- Legacy cards: when used on their own in a dashboard (rather than as sections of the single card), they now show an obsolete notice instead of their content.
- Filtration card: new `show_pump` setting ("Show animated pump" checkbox in the editor) to hide the animated pump in the header; it stays visible by default.
- Graph card: only a blank title falls back to the entity name when a single series is shown (no title otherwise); an entered title, including "Graphique", is shown as-is. The field is no longer pre-filled with "Graphique" and is never filled in automatically.
- Single card: the general title can be cleared. An empty field is no longer replaced with "Flow.io" (only a new card carries that default title); a blank title is not stored in YAML.
- Editor: inputs, outputs, values, choices and settings are picked by entity name in the "Add" menu, and the section list shows that name.
- Cards ported from the original project: header, filtration, treatment, equipment, probes, alarms, system status, override, graph, pool, history, state history, actuators and alarm management.

### Changes
- **Instances**: Flow.io controllers are detected automatically in the Home Assistant device/entity registries; entities are resolved by firmware `unique_id` (independent of the entity_id chosen by the user). Several controllers can coexist and are never mixed. `entity_prefix` and every default instance name are gone; editors offer an **Instance Flow.io** selector, and entity lists are restricted to the selected instance.
- **No direct MQTT**: alarm evaluation uses the native switch `switch.<instance>_alm_enabled` (new firmware entity, see below). Only standard Home Assistant services and entities are used.
- **Design**: every card has a `design` option, `flowio` (default) or `standard`, shared through `src/design.ts` (single wave pattern, shared stylesheet).
- **Header card**: half-circle gauges (default) or horizontal bars (`gauge_style`), bar colour follows the thresholds, custom colours for water and air temperature (`colors`), editable min/max scale (default: entity `min`/`max` attributes, otherwise firmware values), pH/ORP/pressure colour zones.
- **Gauge scales** follow the firmware: water 0–40 °C, air −10–45 °C, pH 6.4–8.4, ORP 350–900 mV, pressure 0–2.5 bar (Nextion dial). pH and ORP use the firmware zones (pH 6.8/7.0/7.6/7.8, ORP 500/620/760/820 mV); pressure uses the Nextion dial zones (green, yellow, orange, red).
- **System status card**: adds the Flow.io software version (read from the device in Home Assistant), the Nextion version and the Remote Display version (the last two only shown when the peripheral is present).
- Alarm lists are de-duplicated; unavailable measurements read “Not broadcast to HA” when the firmware does not publish them (new equipment metrics are disabled by default in the web page “Data broadcast”).
- The former single “Probe” card is removed: the Probes card with one entity replaces it.

### Firmware
- `AlarmModule`: new native `alm_enabled` switch discovered by Home Assistant (documented in `docs/modules/HAModule.md`, covered by `scripts/tests/test_ha_alarm_discovery.py`). **A firmware flash is required** for this entity to appear.
- `platformio.ini`: new independent `homeassistant` environment (`pio run -e homeassistant [-t check|test|e2e|audit|package|release]`). `pio run -e all` does not build or publish the cards.

### Tooling
- Unit tests (vitest) and end-to-end tests (Playwright, run in the official Docker image through `-t e2e`; README screenshots regenerated with `FLOWIO_HA_UPDATE_SNAPSHOTS=1`).
- HACS distribution from GitHub releases (`hacs.json` at the repository root); no repository owner is hard-coded.
- User guide: [docs/GUIDE_UTILISATEUR.md](docs/GUIDE_UTILISATEUR.md) (French), including an addendum on modifying, building and releasing the cards.

## Earlier versions (0.3.x)

Earlier releases of the standalone card project (0.3.3 to 0.3.5) added the alarm-detail, actuator and state-history cards, readable ApexCharts tooltips in dark themes, the “Forced” chip on equipment tiles, native system badges and a mobile-safe System dialog. See [CHANGELOG.md](CHANGELOG.md) for the detailed (French) history.
