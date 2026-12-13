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
      Object.assign(dataValueCatalog[9], {reference:'pd9.tank.remaining_l', group:'Bidons'});
      Object.assign(dataValueCatalog[25], {reference:'pd09.block', group:'Équipement 10'});
      Object.assign(dataValueCatalog[41], {reference:'pd9.uptime_day_s', name:'MCP B1 · Temps de marche du jour'});
      Object.assign(dataValueCatalog[57], {reference:'d09', name:'Pompe chlore'});
      await loadDataValuesPage();
    });
    const rows = page.locator('#dataValuesList tbody tr[data-search]:visible');
    assert.equal(await page.locator('#dataValuesStatus').textContent(), '');
    assert.equal(await rows.count(), 1);
    const titles = await page.locator('.data-values-card h2').allTextContents();
    assert.equal(titles[1], 'D00');
    assert.equal(titles[10], 'D09 — Pompe chlore');
    assert.equal(titles[16], 'D15');
    await page.evaluate(() => {
      document.querySelector('#dataValuesSearch').value = 'pompe chlore';
      applyDataValuesFilter();
    });
    assert.equal(await rows.count(), 20);
    assert.deepEqual(await page.locator('th[scope="rowgroup"]:visible').allTextContents(),
      ['États et commandes','Temps de fonctionnement','Cuve et consommation','Sécurités et diagnostics','Télémétrie']);
    assert.deepEqual((await page.locator('tr:visible .data-value-name-ref').allTextContents()).slice(0,4),
      ['d09','pd9.uptime_day_s','pd9.tank.remaining_l','pd09.block']);
    await page.evaluate(() => {
      document.querySelector('#dataValuesSearch').value = '';
      applyDataValuesFilter();
    });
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
