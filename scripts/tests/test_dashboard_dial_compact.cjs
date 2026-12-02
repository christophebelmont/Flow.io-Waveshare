'use strict';
// Browser regression: compact Web sonde SVG/labels share the arc-end baseline.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const { chromium } = require('playwright');

const root = path.resolve(__dirname, '../..');
const app = fs.readFileSync(path.join(root, 'data/webinterface/app.js'), 'utf8');
const css = fs.readFileSync(path.join(root, 'data/webinterface/app-core.css'), 'utf8');
const start = app.indexOf('    function splitPoolSondeValue(slot) {');
const stop = app.indexOf('    function runtimeMeasureResolvedLabel(', start);
assert(start >= 0 && stop > start, 'production sonde renderer exists');
const renderer = app.slice(start, stop);

async function main() {
  const browser = await chromium.launch({
    headless: true,
    ...(process.env.FLOWIO_TEST_BROWSER ? { executablePath: process.env.FLOWIO_TEST_BROWSER } : {})
  });
  try {
    const page = await browser.newPage({ viewport: { width: 1100, height: 760 } });
    await page.setContent('<html lang="fr"><body><main class="dash-domain"></main></body></html>');
    await page.addStyleTag({ content: css });
    await page.evaluate(code => {
      const make = new Function('document', 'tr', 'formatRuntimeFloatValue', 'isValidHexColor',
        code + '\nreturn buildPoolSondeSlotsGrid;')(
        document, (_key, fallback) => fallback,
        number => String(number), color => /^#[0-9a-f]{6}$/i.test(color));
      document.querySelector('main').appendChild(make([
        { slot: 0, label: 'Eau', value: '20.3 °C', unit: '°C',
          enabled: true, available: true, bgColor: '#3A8EF3',
          displayMode: 'c', rangeMin: 0, rangeMax: 40 },
        { slot: 1, label: 'pH', value: '7.2', unit: '',
          enabled: true, available: true, bgColor: '#21C39C',
          displayMode: 'r', rangeMin: 6, rangeMax: 9 },
        { slot: 2, label: 'BME688 Gas', value: '305.05 kΩ', unit: 'kΩ',
          enabled: true, available: true, bgColor: '#F6AE4B',
          displayMode: 'v' }
      ]));
    }, renderer);
    await page.waitForTimeout(120);
    const geometry = await page.evaluate(() => {
      const gauge = document.querySelector('.status-sonde-slot.is-dial');
      const path = gauge.querySelector('.status-sonde-slot-dial-track');
      const point = path.ownerSVGElement.createSVGPoint();
      point.x = 15; point.y = 85; // Original SVG's arc endpoint.
      const end = point.matrixTransform(path.getScreenCTM());
      const rect = selector => gauge.querySelector(selector).getBoundingClientRect();
      const card = gauge.getBoundingClientRect();
      const svgRect = path.ownerSVGElement.getBoundingClientRect();
      const svgScale = svgRect.width / 160;
      // Original path is y=20..85; its 10-unit stroke extends 5 units.
      const paintedTop = svgRect.top + (20 - 5) * svgScale;
      const paintedBottom = svgRect.top + (85 + 5) * svgScale;
      return {
        baseline: end.y,
        topGap: paintedTop - card.top,
        bottomGap: card.bottom - paintedBottom,
        metric: rect('.status-sonde-slot-metric').bottom,
        min: rect('.status-sonde-slot-dial-ends span:first-child').bottom,
        max: rect('.status-sonde-slot-dial-ends span:last-child').bottom,
        heights: Array.from(document.querySelectorAll('.status-sonde-slot')).map(el => el.getBoundingClientRect().height),
        widths: Array.from(document.querySelectorAll('.status-sonde-slot')).map(el => el.getBoundingClientRect().width),
        viewBox: gauge.querySelector('svg').getAttribute('viewBox'),
        curve: path.getAttribute('d'),
        titleBg: getComputedStyle(gauge.querySelector('.status-sonde-slot-title')).backgroundColor,
        metricBg: getComputedStyle(gauge.querySelector('.status-sonde-slot-metric')).backgroundColor
      };
    });
    assert.equal(geometry.viewBox, '0 0 160 90');
    assert.equal(geometry.curve, 'M 15 85 A 65 65 0 0 1 145 85');
    for (const [label, y] of [['metric', geometry.metric], ['minimum', geometry.min], ['maximum', geometry.max]]) {
      assert(Math.abs(y - geometry.baseline) <= 3,
        label + ' bottom is ' + (y - geometry.baseline) + 'px from arc base');
    }
    assert(Math.abs(geometry.topGap - 3) <= 1, 'painted arc must have 3px top clearance');
    assert(Math.abs(geometry.bottomGap - 3) <= 1, 'painted arc must have 3px bottom clearance');
    assert(geometry.heights[0] <= 67, 'compact dial should naturally be about 66px tall');
    assert(geometry.heights.every(v => Math.abs(v - geometry.heights[0]) < 1),
      'cards retain one common height');
    assert(geometry.widths.every(v => Math.abs(v - geometry.widths[0]) < 1),
      'cards retain one common width');
    assert.equal(geometry.titleBg, 'rgba(0, 0, 0, 0)', 'name stays on the white card');
    assert.equal(geometry.metricBg, 'rgba(0, 0, 0, 0)', 'value stays on the white card');

    await page.setViewportSize({ width: 390, height: 844 });
    await page.waitForTimeout(100);
    const mobile = await page.evaluate(() => ({
      gauges: document.querySelectorAll('.status-sonde-slot.is-dial').length,
      bars: document.querySelectorAll('.status-sonde-slot.is-bar').length,
      values: document.querySelectorAll('.status-sonde-slot.is-value').length,
      overflow: document.documentElement.scrollWidth > document.documentElement.clientWidth
    }));
    assert.deepEqual([mobile.gauges, mobile.bars, mobile.values], [1, 1, 1]);
    assert.equal(mobile.overflow, false, 'no horizontal overflow on mobile');
    console.log('Compact Web sonde dial alignment, height and other modes: PASS');
  } finally {
    await browser.close();
  }
}
main().catch(error => { console.error(error); process.exitCode = 1; });
