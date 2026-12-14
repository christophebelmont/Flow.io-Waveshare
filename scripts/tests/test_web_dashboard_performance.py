"""Dashboard redraw and load regressions. Run with python -m unittest scripts.tests.test_web_dashboard_performance."""
from pathlib import Path
import shutil
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[2]
APP = ROOT / "data/webinterface/app.js"
SOURCE = APP.read_text(encoding="utf-8")


def section(first, last):
    assert first in SOURCE and last in SOURCE, (first, last)
    return SOURCE.split(first, 1)[1].split(last, 1)[0]


class DashboardPerformanceTests(unittest.TestCase):
    def test_equipment_management_requests_enabled_devices_only(self):
        import json
        runtime = json.loads((ROOT / "src/Modules/PoolDeviceModule/text/runtimeui.json").read_text(encoding="utf-8"))
        self.assertIn('"optionsUrl": "/api/runtime/pooldevice_options"', json.dumps(runtime))
        self.assertIn("config.optionsUrl + '?enabled_only=1'", SOURCE)
        server = (ROOT / "src/Modules/Network/WebInterfaceModule/WebInterfaceServer.cpp").read_text(encoding="utf-8")
        self.assertIn('request->hasParam("enabled_only") && !request->hasParam("config")', server)
        self.assertIn("if (meta.used && (!enabledOnly || meta.enabled))", server)
        self.assertIn("/api/runtime/pooldevice_options?config=1", SOURCE)

    def test_domain_specific_redraw_preserves_sse_and_commands(self):
        domain = section("function renderPoolMeasuresGrid(changedDomain)",
                         "// The header and ConfigStore select share")
        self.assertIn("domainKey !== domain", domain)
        self.assertIn("domain === 'sondes'", domain)
        self.assertIn("domain === 'mode'", domain)
        self.assertIn("reconcileDashboardMeasureCards", domain)
        self.assertIn("new EventSource('/api/runtime/events')", SOURCE)
        self.assertIn("}, 10000);", SOURCE)
        for marker in ("async function executeRuntimeAction(",
                       "async function applyDashboardMode(",
                       "refreshRuntimeActionDialog(selected)",
                       "fetchRuntimeValues(ids)",
                       "async function fetchPoolDashboardSlots()"):
            self.assertIn(marker, SOURCE)

    def test_sensors_keep_exact_same_four_hero_gauges(self):
        gauge = section("function renderDashboardGauges()",
                        "function refreshPoolMeasuresView(changedDomain)")
        self.assertIn("dashboardGaugeDefs.forEach(", gauge)
        self.assertIn("updateDashboardGaugeNode(previous, slot)", gauge)
        self.assertNotIn("dashGauges.replaceChildren()", gauge)
        self.assertIn("wrap.dataset.gaugeKey = slot.key", SOURCE)
        updater = section("function updateDashboardGaugeNode(wrap, slot)",
                          "function renderDashboardGauges()")
        for marker in ("splitPoolSondeValue(slot)", "slot.rangeMin",
                       "slot.rangeMax", "'is-unavailable'", "parts.unit",
                       "parts.value", "slot.label"):
            self.assertIn(marker, updater)
        for key in ("'pool.water_temp'", "'pool.air_temp'", "'pool.ph'", "'pool.orp'"):
            self.assertIn(key, SOURCE)

    def test_tabs_keep_focus_handlers_on_runtime_updates(self):
        tabs = section("function renderMeasureDomainTabs()",
                       "function selectMobileMeasureDomain(domainKey)")
        self.assertIn("tabs.length === runtimeMeasureDomainKeys.length", tabs)
        self.assertIn("tab.dataset.domain === runtimeMeasureDomainKeys[index]", tabs)
        self.assertIn("tab.classList.toggle('is-loading'", tabs)
        self.assertIn("tab.setAttribute('aria-selected'", tabs)
        self.assertIn("tab.addEventListener('keydown'", tabs)
        selection = section("function selectMobileMeasureDomain(domainKey)",
                            "function poolMeasureDomainHasRenderableData")
        self.assertIn("card.classList.toggle('is-mobile-selected'", selection)
        self.assertNotIn("renderPoolMeasuresGrid()", selection)

    def test_read_every_module_and_preserve_dynamic_values(self):
        docs = section("async function poolConfigEnsureDocs()",
                       "function poolConfigHeroSummary(")
        configuration = section("async function loadPoolConfig(forceRefresh)",
                                "function stopPoolAiPreviewPolling()")
        for name, body in (("docs", docs), ("config", configuration)):
            with self.subTest(section=name):
                self.assertIn("Math.min(2,", body)
                self.assertIn("await Promise.all(", body)
        self.assertIn("poolConfigModuleDefs.concat(poolDisinfectionModeDefs)", configuration)
        self.assertIn("modules[payload.module] = payload.data", configuration)
        self.assertIn("poolConfigRender(modules, alarmSlots)", configuration)
        self.assertIn("if (reqSeq !== poolConfigReqSeq) return", configuration)

    def test_catalogue_singleflight_per_cycle_not_stale_cache(self):
        batch = section("async function loadDashboardValueCatalog()",
                        "async function loadPoolMeasureDomain(")
        self.assertIn("if (dashboardValueCatalogPromise) return dashboardValueCatalogPromise", batch)
        self.assertIn("dashboardValueCatalogPromise = null", batch)
        self.assertIn("loadDataValueCatalog()", batch)
        self.assertIn("[0, 250, 600]", batch)
        state = section("async function loadPoolMeasureDomain(domainKey, forceRefresh)",
                        "async function refreshDashboardMeasureDomains(")
        self.assertIn("if (!forceRefresh && state.loadPromise)", state)
        self.assertIn("state.loadPromise = task", state)
        self.assertIn("state.requestSeq = requestSeq", state)
        self.assertIn("refreshPoolMeasuresView(cleanDomain)", state)
        self.assertIn("fetchRuntimeValues(dashboardGaugeDefs.map((def) => def.id))", state)

    @unittest.skipUnless(shutil.which("node"), "Node.js not installed")
    def test_dom_reuse_and_two_worker_limit(self):
        test = ROOT / "scripts/tests/web_dashboard_incremental_dom.test.js"
        subprocess.run(["node", str(test), str(APP)], check=True,
                       stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)


if __name__ == "__main__":
    unittest.main()
