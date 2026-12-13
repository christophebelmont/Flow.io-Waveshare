const assert = require('node:assert/strict');
const fs = require('node:fs');
const { chromium } = require('playwright');
const source = fs.readFileSync('data/webinterface/app.js', 'utf8');
(async () => {
  const browser = await chromium.launch({executablePath: process.env.FLOWIO_TEST_BROWSER || undefined});
  try {
    const page = await browser.newPage();
    await page.setContent('<input id="dataValuesSearch"><div id="dataValuesStatus"></div><div id="dataValuesList"></div>');
    await page.addStyleTag({path:'data/webinterface/app-core.css'});
    await page.addScriptTag({content: source.slice(source.indexOf('    let dataValueCatalog ='), source.indexOf('    function renderDataValuesChips()')) +
      source.slice(source.indexOf('    function applyDataValuesFilter()'), source.indexOf('    function dataValuesDirtyCount()'))});
    await page.evaluate(async () => {
      const noop = () => {};
      Object.assign(window, {tr:(_,label)=>label, loadDataValueCatalog:noop, renderDataValuesChips:noop,
        renderDataValuesIntro:noop, updateDataValuesDirtyState:noop, bindDataValuesToolbar:noop});
      dataValueCatalog = Array.from({length: 322}, (_,id) => ({
        id, name:'Test '+id, reference:'ref'+id, config_path:'path'+id, value:true,
        group:'Device '+(id%16), available:id<321, equipment_slot:id ? id%16 : null
      }));
      await loadDataValuesPage();
    });
    const rows = page.locator('#dataValuesList tbody tr:visible');
    assert.equal(await page.locator('#dataValuesStatus').textContent(), '');
    assert.equal(await rows.count(), 1);
    await page.locator('.data-values-collapse-btn').first().click();
    assert.equal(await rows.count(), 21);
    await rows.nth(1).locator('.data-values-cap').first().click();
    for (const query of ['ref321','ref320','']) {
      await page.evaluate(q => {
        document.querySelector('#dataValuesSearch').value = q;
        applyDataValuesFilter();
      }, query);
      assert.equal(await rows.count(), query ? 1 : 21);
    }
    assert.equal(await rows.nth(1).locator('.data-values-cap').first().getAttribute('aria-pressed'),'true');
    console.log('PASS: collapsed groups, search, restore and edits across 322 entries');
  } finally { await browser.close(); }
})().catch(err => {console.error(err); process.exitCode = 1;});
