#!/usr/bin/env python3
"""Regression tests for ordered Web-only Sondes list, labels, modes and colours.

Run: python3 -m unittest scripts.tests.test_web_sonde_presentation
Native firmware compilation and ESP32/Nextion testing remain separate.
"""
import json
from pathlib import Path
import shutil
import subprocess
import textwrap
import unittest

ROOT = Path(__file__).resolve().parents[2]
APP = ROOT / "data/webinterface/app.js"
UI = APP.read_text(encoding="utf-8")
CSS = (ROOT / "data/webinterface/app-core.css").read_text(encoding="utf-8")
WEB = (ROOT / "src/Modules/Network/WebInterfaceModule/WebInterfaceServer.cpp").read_text(encoding="utf-8")
HEADER = (ROOT / "src/Modules/Network/WebInterfaceModule/WebInterfaceModule.h").read_text(encoding="utf-8")


class WebSondePresentationTests(unittest.TestCase):
    def test_existing_tft_selection_is_not_replaced(self):
        self.assertIn('kWebSensorSelectionNvsKey = "hmiwbsns"', WEB)
        self.assertIn('webSensorSelectionVar_.jsonName = "runtime_ui_ids"', WEB)
        self.assertIn('persistentKeyExists(kWebSensorSelectionNvsKey, stored)', WEB)
        self.assertIn('waveshareLoadDashboardSlotConfig_(cfgStore_, i, slot)', WEB)
        self.assertIn('if (!count) snprintf(csv, sizeof(csv), "-")', WEB)
        self.assertIn("webParseSensorSelection_(webSelectionCsv", WEB)
        self.assertIn("cfgStore_->set(webSensorSelectionVar_, normalized)", WEB)

    def test_presentation_is_persistent_and_validated(self):
        self.assertIn('kWebSensorPresentationNvsKey = "hmiwbprs"', WEB)
        self.assertIn('kWebSensorPresentationBlobNvsKey = "hmiwbprb"', WEB)
        self.assertIn('webSensorPresentationVar_.nvsKey = kWebSensorPresentationBlobNvsKey;', WEB)
        self.assertIn('webSensorPresentationVar_.blobString = true;', WEB)
        self.assertIn('webSensorPresentationVar_.jsonName = "presentation"', WEB)
        self.assertIn('webSensorPresentationVar_.moduleName = "hmi/web/sondes"', WEB)
        self.assertIn('cfg.registerVar(webSensorPresentationVar_);', WEB)
        self.assertIn('webSensorPresentationVar_.validateText = webValidatePresentationConfigText_;', WEB)
        self.assertIn("char webSensorSelection_[512]", HEADER)
        self.assertIn("char webSensorPresentation_[12288]", HEADER)
        self.assertIn("if (entries.size() > kWebDashboardMaxSensorSelections)", WEB)
        self.assertIn("strlen(name) > 48U", WEB)
        self.assertIn("strlen(color) != 7U", WEB)
        self.assertIn("isxdigit", WEB)
        self.assertIn("mode[0] != 'a' && mode[0] != 'r' && mode[0] != 'v' && mode[0] != 'c'", WEB)
        self.assertIn("item.size() != 4U && item.size() != 6U", WEB)
        self.assertIn("if (!isfinite(lower) || !isfinite(upper) || !(upper > lower))", WEB)
        self.assertIn('response.print(",\\\"range_min\\\":");', WEB)
        self.assertIn('response.print(",\\\"range_max\\\":");', WEB)
        self.assertIn("if (!selected) return false", WEB)
        self.assertIn("seen[i] == id", WEB)
        self.assertNotIn("char presentation[sizeof(webSensorPresentation_)]", WEB)

    def test_capacity_64_end_to_end_and_tft_separation(self):
        self.assertIn("kWebDashboardMaxSensorSelections = 64U;", WEB)
        self.assertIn("kWaveshareDashboardSensorSlotCount = 10U;", WEB)
        self.assertIn("RuntimeUiId selected[kWebDashboardMaxSensorSelections]", WEB)
        self.assertIn("entries.size() > kWebDashboardMaxSensorSelections", WEB)
        self.assertIn("webParseSensorSelection_(requested, selected, kWebDashboardMaxSensorSelections, count)", WEB)
        self.assertIn('let maxSelections = 64;', UI)
        self.assertIn("Number(settings.max) : 64;", UI)
        self.assertIn("slot.slot < 64", UI)
        self.assertIn("Number(slot.slot) < 64", UI)

    def test_large_presentation_blob_persistence_and_migration(self):
        self.assertIn("SpiRamJsonDocument doc(16384);", WEB)
        self.assertIn("SpiRamJsonDocument presentationDoc(hasPresentation ? 16384 : 0U);", WEB)
        self.assertIn("strlen(json) < 12288U", WEB)
        self.assertIn("webSensorPresentationVar_.blobString = true;", WEB)
        self.assertIn("cfgStore_->readRuntimeString(kWebSensorPresentationNvsKey,", WEB)
        self.assertIn("cfgStore_->writeRuntimeBlob(kWebSensorPresentationBlobNvsKey,", WEB)
        self.assertIn('kWebSensorPresentationNvsKey = "hmiwbprs"', WEB)
        self.assertIn('kWebSensorPresentationBlobNvsKey = "hmiwbprb"', WEB)
        # 64 distinct 5-digit ids must fit the 512-byte selection buffer.
        ids = ','.join(str(65000 + i) for i in range(64))
        self.assertEqual(len(ids), 383)
        self.assertLess(len(ids), 512)
        # Worst-case ordinary friendly names and six-field records fit.
        rows = [[65000 + i, 'Sonde très détaillée 123456789012345', '#A1B2C3', 'c', -999.99, 999.99]
                for i in range(64)]
        encoded = json.dumps(rows, separators=(',', ':'), ensure_ascii=False).encode('utf-8')
        self.assertLess(len(encoded), 12288)

    def test_api_round_trip_preserves_order_and_presentation(self):
        self.assertIn('server_.on("/api/runtime/web_sondes", HTTP_GET', WEB)
        self.assertIn('server_.on("/api/runtime/web_sondes", HTTP_POST', WEB)
        self.assertIn('response->print("],\\\"presentation\\\":");', WEB)
        self.assertIn("webValidateSensorPresentation_(presentation, selected, count)", WEB)
        self.assertIn("presentation[0] ? presentation : \"[]\"", WEB)
        self.assertIn("presentation: presentationJson", UI)
        self.assertIn("ids: ids.join(',')", UI)
        self.assertIn("const ids = selected.map((item) => item.id)", UI)
        self.assertIn("selected[index - 1]", UI)
        self.assertIn("selected[index + 1]", UI)
        self.assertIn("selected.splice(index, 1)", UI)

    def test_display_reuses_available_range_and_no_empty_gauge(self):
        self.assertIn("displayMode: String(slot && slot.display_mode", UI)
        self.assertIn("hasRange && slot.displayMode !== 'v'", UI)
        self.assertIn("if (slot.displayMode === 'c')", UI)
        self.assertIn("rangeBox.append(makeBound('Minimum', 'min'), makeBound('Maximum', 'max'));", UI)
        self.assertIn("item.max <= item.min", UI)
        self.assertIn("color.type = 'color';", UI)
        self.assertIn("tile.style.setProperty('--sonde-color', color);", UI)
        self.assertNotIn("tile.style.borderLeft = '4px solid ' + color", UI)
        self.assertIn("stroke:var(--sonde-color,var(--primary));", CSS)
        self.assertIn("background:var(--sonde-color,var(--primary));", CSS)
        self.assertIn("color:var(--sonde-color,var(--text));", CSS)
        self.assertIn("colors[selected.length % colors.length]", UI)

    def test_sensor_grid_uses_responsive_auto_columns(self):
        # The bento dashboard had higher-specificity fixed 1/2/3-column rules.
        # The last scoped rule must beat those without changing alarm/equipment layouts.
        selector = ".dash-col .dash-domain .status-sonde-slot-grid,"
        self.assertIn(selector, CSS)
        self.assertIn("grid-template-columns:repeat(auto-fill,minmax(min(100%,var(--sonde-card-width,190px)),1fr));", CSS)
        self.assertGreater(CSS.rfind(selector), CSS.rfind(".dash-col .dash-domain .status-sonde-slot-grid{grid-template-columns:1fr;"))
        self.assertIn("align-items:start;", CSS)

    def test_uniform_cards_color_brace_and_black_text(self):
        self.assertIn("tile.classList.add('is-value');", UI)
        self.assertIn("tile.classList.add('is-bar');", UI)
        self.assertIn("tile.classList.add('is-dial');", UI)
        self.assertIn("grid-auto-rows:var(--sonde-card-height,auto);", CSS)
        self.assertIn("height:var(--sonde-card-height,auto);", CSS)
        self.assertNotIn("grid-auto-rows:160px;", CSS)
        self.assertNotIn("height:160px;", CSS)
        self.assertIn(".dash-domain .status-sonde-slot::before{", CSS)
        self.assertIn("border-left:4px solid var(--sonde-color,var(--primary));", CSS)
        self.assertIn("position:absolute;z-index:1;left:15px;right:6px;top:17px;", CSS)
        self.assertIn("color:#111;", CSS)
        self.assertIn("background:var(--sonde-color,var(--primary));", CSS)
        self.assertIn("stroke:var(--sonde-color,var(--primary));", CSS)

    def test_dial_keeps_arc_geometry_but_removes_blank_top(self):
        # Same original path and horizontal scale: crop only unused space
        # BELOW the arc. Top shift places painted arc 3px from the card edge.
        self.assertIn("svg.setAttribute('viewBox', '0 0 160 90');", UI)
        self.assertIn("const d = 'M 15 85 A 65 65 0 0 1 145 85';", UI)
        self.assertNotIn("svg.setAttribute('viewBox', '0 12 160 93');", UI)
        self.assertIn("position:relative;width:min(100%,128px);margin:-16px auto 0;", CSS)

    def test_dial_text_and_scale_labels_align_without_changing_arc(self):
        # The approved compact gauge keeps the original arc/viewBox. The
        # title/value and min/max share its bottom endpoint baseline.
        self.assertIn("svg.setAttribute('viewBox', '0 0 160 90');", UI)
        self.assertIn("const d = 'M 15 85 A 65 65 0 0 1 145 85';", UI)
        self.assertIn("position:absolute;z-index:1;left:15px;right:6px;top:17px;", CSS)
        self.assertIn("margin-top:-16px;font-size:10px;", CSS)
        self.assertIn("padding-bottom:7px;", CSS)
        self.assertNotIn("top:32px;\n  width:auto;display:flex;flex-direction:column;align-items:center;", CSS)
        # No background tag or altered gauge stroke: black text on the original
        # neutral card, with the selected colour confined to the arc.
        self.assertIn("color:#111;", CSS)
        self.assertIn("stroke:var(--sonde-color,var(--primary));", CSS)

    def test_intrinsic_sizing_prevents_truncated_sensor_labels(self):
        self.assertIn("function sizePoolSondeCards(grid) {", UI)
        self.assertIn("context.measureText(label).width", UI)
        self.assertIn("const content = card.classList.contains('is-dial')", UI)
        self.assertIn("title + metric + 6", UI)
        self.assertIn("Math.ceil(bottom + bottomPadding)", UI)
        self.assertIn("grid.style.setProperty('--sonde-card-width'", UI)
        self.assertIn("grid.style.setProperty('--sonde-card-height'", UI)
        self.assertIn("requestAnimationFrame(() => {", UI)
        self.assertIn("sizePoolSondeCards(grid);", UI)
        self.assertIn("observePoolSondeGrid(grid);", UI)
        self.assertIn("activeSondeGridObserver.disconnect();", UI)
        self.assertIn("entry.target.style.removeProperty('--sonde-card-height');", UI)
        self.assertIn("grid.style.removeProperty('--sonde-card-height');", UI)
        self.assertIn("document.fonts.ready.then(() => {", UI)
        self.assertIn("if (grid.isConnected) sizePoolSondeCards(grid);", UI)
        self.assertIn("white-space:normal;overflow:visible;text-overflow:clip;overflow-wrap:anywhere;", CSS)
        self.assertIn("max-width:100%;white-space:nowrap;", CSS)

    def test_dense_sensor_spacing_and_no_stretched_tracks(self):
        self.assertIn("if (sondesPanel) sondesPanel.classList.add('dash-panel-sondes');", UI)
        self.assertIn(".dash-panel-sondes{padding:8px;}", CSS)
        self.assertIn("margin-bottom:6px;", CSS)
        self.assertIn("grid-template-columns:repeat(auto-fill,min(100%,var(--sonde-card-width,170px)));", CSS)
        self.assertIn("gap:4px;", CSS)
        self.assertIn("padding:6px 6px 6px 15px;", CSS)
        self.assertIn("left:3px;top:5px;bottom:5px;", CSS)
        self.assertIn("let commonWidth = 164;", UI)
        self.assertIn("title + metric + 6", UI)
        self.assertIn("Math.ceil(content + chrome + 3)", UI)
        self.assertIn("height:30px;", CSS)
        self.assertIn("min-height:30px;", CSS)
        # Later overrides, not previous legacy auto-fill rules, own the actual layout.
        self.assertGreater(
            CSS.rfind("grid-template-columns:repeat(auto-fill,min(100%,var(--sonde-card-width,170px)));"),
            CSS.rfind("grid-template-columns:repeat(auto-fill,minmax(min(100%,var(--sonde-card-width,190px)),1fr));")
        )

    def test_management_buttons_match_equipment_header(self):
        self.assertIn("header.className = 'runtime-management-header web-sonde-management-header';", UI)
        self.assertIn("headerHeading.append(heading, count);", UI)
        self.assertIn("actions.append(selectAll, selectNone, save, close);", UI)
        self.assertIn("close.appendChild(buildRuntimeActionIcon('close'));", UI)
        self.assertIn("dialog.append(header, description, addRow, list, feedback);", UI)
        self.assertNotIn("dialog.append(heading, description, count, addRow, list, feedback, actions);", UI)

    def test_config_docs_describe_both_fields(self):
        docs = json.loads((ROOT / "src/Modules/Network/WebInterfaceModule/text/cfgdocs.fr.json")
                          .read_text(encoding="utf-8"))["docs"]
        self.assertIn("hmi/web/sondes/runtime_ui_ids", docs)
        self.assertIn("hmi/web/sondes/presentation", docs)

    @unittest.skipUnless(shutil.which("node"), "Node.js not installed")
    def test_real_renderer_range_value_and_order(self):
        program = textwrap.dedent(r"""
            const assert = require('node:assert/strict');
            const fs = require('node:fs');
            const source = fs.readFileSync(process.argv[1], 'utf8');
            const start = source.indexOf('    function splitPoolSondeValue(slot) {');
            const stop = source.indexOf('    function runtimeMeasureResolvedLabel(', start);
            assert.ok(start >= 0 && stop > start);
            class Node {
              constructor(name) {
                this.name = name;
                this.className = '';
                this.children = [];
                this.style = {setProperty: (name, value) => {this.style[name] = value;}};
                this.attributes = {};
                this.classList = {add: value => this.className += ' ' + value};
              }
              appendChild(child) {this.children.push(child); return child;}
              append(...children) {this.children.push(...children);}
              setAttribute(key, value) {this.attributes[key] = value;}
            }
            const factory = new Function(
              'document','tr','isValidHexColor','formatRuntimeFloatValue',
              source.slice(start, stop) + '\nreturn buildPoolSondeSlotsGrid;');
            const make = factory(
              {createElement: type => new Node(type), createElementNS: (ns, type) => new Node(type)},
              (key, fallback) => fallback,
              color => /^#[0-9a-f]{6}$/i.test(color),
              number => String(number)
            );
            const grid = make([
              {slot:1,enabled:true,available:true,label:'Power',value:'1.89 W',
               unit:'W',bgColor:'#ff5500',displayMode:'v'},
              {slot:0,enabled:true,available:true,label:'pH',value:'7.2',
               unit:'',bgColor:'#00ff88',displayMode:'a',rangeMin:6.5,rangeMax:8.5},
              {slot:2,enabled:true,available:true,label:'Water',value:'28 °C',
               unit:'°C',bgColor:'#335599',displayMode:'v',rangeMin:10,rangeMax:40},
              {slot:3,enabled:true,available:true,label:'Air',value:'22.1 °C',
               unit:'°C',bgColor:'#10cacc',displayMode:'c',rangeMin:-10,rangeMax:45},
            ]);
            assert.equal(grid.children.length, 4);
            assert.equal(grid.children[0].children[0].children[0].textContent, 'pH');
            const hasGauge = tile => tile.children.some(c => c.className === 'status-sonde-slot-range');
            assert.ok(hasGauge(grid.children[0]));
            assert.ok(!hasGauge(grid.children[1]));
            assert.ok(!hasGauge(grid.children[2]));
            assert.equal(grid.children[1].style['--sonde-color'], '#ff5500');
            assert.equal(grid.children[3].style['--sonde-color'], '#10cacc');
            assert.ok(grid.children[3].className.includes('is-dial'));
            assert.equal(grid.children[3].children[1].attributes['aria-valuenow'], '22.1');
            assert.equal(grid.children[3].children[1].children[0].children[1].attributes['stroke-dasharray'], '58.36 100');
            const many = Array.from({length: 65}, (_, index) => ({
              slot:index,enabled:true,available:true,
              label:'Sonde ' + index,value:'42 mA',unit:'mA',
              bgColor:'#2266ee',displayMode:index % 2 ? 'v' : 'c',
              rangeMin:0,rangeMax:100
            }));
            const sixtyFour = make(many);
            assert.equal(sixtyFour.children.length, 64);
            assert.equal(sixtyFour.children[63].children[0].children[0].textContent, 'Sonde 63');
            assert.ok(sixtyFour.children[63].className.includes('is-value'));
        """)
        subprocess.run(["node", "-e", program, str(APP)], cwd=ROOT, check=True,
                       stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)


if __name__ == "__main__":
    unittest.main()
