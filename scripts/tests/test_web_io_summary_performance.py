"""Regression checks for the Flow.io wiring page's incremental rendering."""
from pathlib import Path
import json
import re
import shutil
import subprocess
import textwrap
import unittest

ROOT = Path(__file__).resolve().parents[2]
APP = ROOT / "data/webinterface/app.js"
SOURCE = APP.read_text(encoding="utf-8")


def section(begin: str, end: str) -> str:
    return SOURCE.split(begin, 1)[1].split(end, 1)[0]


class IoSummaryPerformanceTests(unittest.TestCase):
    def test_api_and_dynamic_refresh_contract_unchanged(self):
        for marker in (
            "/api/io/topology", "/api/io/runtime",
            "runtimeRevision !== topologyRevision",
            "mergeIoTopologyAndRuntime(topology, runtime)",
            "return refreshIoSummary(false);",
            "}, 10000);",
            "function createIoDeviceStateBadge(row)",
            "function createIoDirectionBadge(direction)",
        ):
            with self.subTest(marker=marker):
                self.assertIn(marker, SOURCE)

    def test_all_four_tables_and_six_cards_preserved(self):
        render = section("function renderIoSummary(data)",
                         "function mergeIoTopologyAndRuntime(topology, runtime)")
        self.assertEqual(render.count("sections.push(createIoCompactTable("), 4)
        self.assertEqual(render.count("appendIoSummaryCard("), 6)
        for key in ("'drivers'", "'binding-ports'", "'io-slots'", "'domain-slots'"):
            self.assertIn(key, render)
        self.assertIn("ioSummaryTables.insertBefore(section", render)
        self.assertNotIn("ioSummaryTables.innerHTML = ''", render)
        self.assertNotIn("ioSummaryCards.innerHTML = ''", render)

    def test_ioslots_columns_match_wiring_request(self):
        # Both loading placeholders and the live table must expose the same
        # columns. The underlying topology/runtime payload is not changed.
        expected = [
            "io_slot", "config_name", "resolved_binding_port", "driver",
            "channel", "state", "last_value", "error",
        ]
        live = section(
            "sections.push(createIoCompactTable(\n          tr('io.table.ioSlots', 'IOSlots'),",
            "sections.push(createIoCompactTable(\n          tr('io.table.domainSlots', 'DomainSlots'),",
        )
        self.assertEqual(re.findall(r"\\{ key: '([^']+)'", live), expected)
        self.assertIn("tr('io.col.resolvedPort', 'Port')", live)
        loading = section(
            "ioSummaryTables.appendChild(createIoSummaryTableSkeleton(\n          tr('io.table.ioSlots', 'IOSlots'),",
            "ioSummaryTables.appendChild(createIoSummaryTableSkeleton(\n          tr('io.table.domainSlots', 'DomainSlots'),",
        )
        loading_labels = re.findall(r"tr\\('io\\.col\\.([^']+)'", loading)
        self.assertEqual(loading_labels, [
            "slot", "configName", "resolvedPort", "driver",
            "channel", "state", "lastValue", "error",
        ])
        for locale in ("fr", "en"):
            with self.subTest(locale=locale):
                translations = json.loads(
                    (ROOT / "data/webinterface/i18n" / (locale + ".json")).read_text(encoding="utf-8")
                )
                self.assertEqual(translations.get("translations", {}).get("io.col.resolvedPort"), "Port")

    def test_coalesced_network_reads_preserve_revision_check(self):
        topology = section("async function fetchIoTopology(forceRefresh)",
                           "async function fetchIoRuntime()")
        self.assertIn("ioTopologyLoadPromise", topology)
        refresh = section("function refreshIoSummary(forceRefresh)",
                          "async function onIoSummaryPageShown()")
        self.assertIn("if (ioSummaryRefreshPromise) return ioSummaryRefreshPromise", refresh)
        self.assertIn("ioSummaryLoadedOnce = true", refresh)
        self.assertIn("if (!ioSummaryLoadedOnce && ioSummaryTables)", refresh)
        self.assertIn("await refreshIoSummary(!ioSummaryLoadedOnce && !ioTopologyCache)", SOURCE)

    @unittest.skipUnless(shutil.which("node"), "Node.js not installed")
    def test_dom_reuse_and_one_row_update(self):
        script = textwrap.dedent(r"""
            const assert = require('node:assert/strict');
            const fs = require('node:fs');
            const source = fs.readFileSync(process.argv[1], 'utf8');
            const extract = (start, end) => {
              const i = source.indexOf(start), j = source.indexOf(end, i + start.length);
              assert.ok(i >= 0 && j > i);
              return source.slice(i, j);
            };
            class FakeNode {
              constructor(tagName) {
                this.tagName = tagName;
                this.children = [];
                this._text = '';
                this.className = '';
                this.classList = {contains: (cls) => this.className.split(/\s+/).includes(cls)};
              }
              set textContent(value) { this._text = String(value); this.children = []; }
              get textContent() { return this._text + this.children.map(c => c.textContent).join(''); }
              appendChild(child) { this.children.push(child); return child; }
              replaceChildren(...children) { this._text = ''; this.children = [...children]; }
              replaceChild(next, previous) {
                const index = this.children.indexOf(previous);
                assert.ok(index >= 0);
                this.children[index] = next;
              }
              setAttribute(name, value) { this[name] = String(value); }
              querySelector(selector) {
                const queue = [...this.children];
                while (queue.length) {
                  const node = queue.shift();
                  if (selector.startsWith('.')
                      ? node.className.split(/\s+/).includes(selector.slice(1))
                      : node.tagName === selector) return node;
                  queue.push(...node.children);
                }
                return null;
              }
            }
            let created = 0;
            const document = {createElement: tag => { created++; return new FakeNode(tag); }};
            const tableSource = extract(
              '    function createIoCompactTable(title, columns, rows, cacheKey) {',
              '    function createIoSummaryTableSkeleton(');
            const cache = new Map();
            const table = locale => new Function(
              'document', 'Node', 'ioSummaryTableViews', 'ioSummaryText', 'tr', 'webUiLocale',
              tableSource + '\nreturn createIoCompactTable;'
            )(document, FakeNode, cache, (v, fallback) => String(v ?? '').trim() || fallback || '-',
              (key, fallback) => fallback, locale);
            const fr = table('fr');
            const columns = [
              {key: 'slot', label: 'Slot'},
              {key: 'state', label: 'Etat', render: row => {
                const badge = document.createElement('span');
                badge.textContent = row.state;
                return badge;
              }}
            ];
            const original = fr('IOSlots', columns,
              [{slot: 'a00', state: 'active'}, {slot: 'a01', state: 'sleeping'}], 'io-slots');
            const afterFirst = created;
            const same = fr('IOSlots', columns,
              [{slot: 'a00', state: 'active'}, {slot: 'a01', state: 'sleeping'}], 'io-slots');
            assert.equal(same, original);
            assert.equal(created, afterFirst, 'unchanged data must create no new nodes');
            const changed = fr('IOSlots', columns,
              [{slot: 'a00', state: 'active'}, {slot: 'a01', state: 'error'}], 'io-slots');
            assert.equal(changed, original);
            assert.equal(created, afterFirst + 1, 'one changed badge, one new node');
            assert.ok(changed.textContent.includes('error'));
            const english = table('en')('IO Slots',
              [{key: 'slot', label: 'Slot'}, {key: 'state', label: 'State'}],
              [{slot: 'a00', state: 'active'}, {slot: 'a01', state: 'error'}], 'io-slots');
            assert.notEqual(english, original, 'locale changes must recreate headings');
            const cards = new FakeNode('div');
            const cardSource = extract(
              '    function appendIoSummaryCard(title, value, summary, state) {',
              '    function appendIoSummarySkeletonCard(');
            const card = new Function('document', 'ioSummaryCards', 'ioSummaryStateClass',
              'let ioSummaryCardRenderIndex = 0;\n' + cardSource +
              '\nreturn {add: appendIoSummaryCard, reset: () => { ioSummaryCardRenderIndex = 0; }};'
            )(document, cards, state => 'is-' + state);
            card.reset(); card.add('BindingPorts', '3/4', 'Ports actifs', 'active');
            const originalCard = cards.children[0];
            card.reset(); card.add('BindingPorts', '4/4', 'Ports actifs', 'active');
            assert.equal(cards.children[0], originalCard, 'summary card should be reused');
            assert.equal(originalCard.querySelector('.io-summary-card-value').textContent, '4/4');
        """)
        subprocess.run(["node", "-e", script, str(APP)], cwd=ROOT, check=True,
                       stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)


if __name__ == "__main__":
    unittest.main()
