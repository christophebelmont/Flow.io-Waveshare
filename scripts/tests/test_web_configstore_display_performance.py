"""Prevent redundant ConfigStore web redraws without changing stored data."""
from pathlib import Path
import unittest

APP = (Path(__file__).resolve().parents[2] /
       "data/webinterface/app.js").read_text(encoding="utf-8")


def section(start, end):
    return APP.split(start, 1)[1].split(end, 1)[0]


class ConfigStoreDisplayPerformanceTests(unittest.TestCase):
    def test_existing_locale_does_not_redraw_config_fields(self):
        same_locale = section("if (webUiLocale === normalized) {",
                              "webUiLocale = normalized;")
        self.assertNotIn("refreshCfgDocLocaleRuntime(", same_locale)
        # Actual locale changes must still update ConfigStore translations.
        changed_locale = section("webUiLocale = normalized;",
                                 "async function fetchConfiguredWebUiLocale()")
        self.assertIn("refreshCfgDocLocaleRuntime(true)", changed_locale)

    def test_page_entry_reuses_docs_but_recovers_missing_translations(self):
        entry = section("async function onControlPageShown()",
                        "async function onCalibrationPageShown()")
        self.assertIn("await ensureFlowCfgLoaded(false)", entry)
        self.assertNotIn("refreshCfgDocLocaleRuntime(true)", entry)
        self.assertIn("flowCfgDocI18nLocale !== normalizeWebUiLocale(webUiLocale)", entry)
        self.assertIn("await refreshCfgDocLocaleRuntime(false)", entry)

    def test_async_io_names_update_only_affected_label(self):
        name_fetch = section("async function fetchCfgTreeNodeTextName(pathValue)",
                             "function updateCfgTreeVisibleNodeLabel(pathValue)")
        self.assertIn("/api/flowcfg/module?name=", name_fetch)
        self.assertIn("updateCfgTreeVisibleNodeLabel(cleanPath)", name_fetch)
        self.assertNotIn("renderFlowCfgTree()", name_fetch)
        self.assertIn("cfgTreeVisibleNameLabels.set(cleanPath", APP)
        self.assertIn("cfgTreeVisibleNameLabels.clear()", APP)

    def test_io_name_requests_are_bounded_and_stale_results_ignored(self):
        self.assertIn("cfgTreeNameMaxConcurrentReads = 3", APP)
        self.assertIn("await acquireCfgTreeNameReadSlot()", APP)
        self.assertIn("releaseCfgTreeNameReadSlot()", APP)
        self.assertIn("generation !== cfgTreeNameGeneration", APP)
        self.assertIn("cfgTreeNameGeneration += 1", APP)

    def test_configuration_read_write_and_docs_are_preserved(self):
        for contract in (
            "async function chargerFlowCfgModule(moduleName)",
            "async function chargerCfgChildren(prefix, forceReload)",
            "async function ensureCfgDocsForModule(moduleName)",
            "function renderConfigFields(containerEl, moduleName, dataObj, options)",
            "function buildFlowCfgPatchJson()",
            "async function appliquerPrimaryCfg()",
            "async function exportFlowCfgBackup()",
            "/api/flowcfg/apply",
        ):
            with self.subTest(contract=contract):
                self.assertIn(contract, APP)


if __name__ == "__main__":
    unittest.main()
