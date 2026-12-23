import { test, expect } from '@playwright/test';

test('carte graphique : bandeau Min · Moy · Max affiché ou masqué', async ({ page }) => {
  await page.goto('/demo/cards.html?design=standard');
  const card = page.locator('flowio-graph-card');
  await expect(card.locator('flowio-graph-chart [data-chart=apexcharts]')).toBeVisible();
  await expect(card.locator('.stats')).toHaveCount(1);
  await page.evaluate(() => {
    const el = document.querySelector('flowio-graph-card') as HTMLElement & { setConfig: (config: unknown) => void };
    el.setConfig({ instance: 'unit_a', entities: ['sensor.unit_a_io_wat_tmp'], hours_to_show: 12, chart_type: 'line', show_stats: false });
  });
  await expect(card.locator('.stats')).toHaveCount(0);
  await expect(card.locator('flowio-graph-chart [data-chart=apexcharts]')).toBeVisible();
});

test('carte graphique : titre vide = nom de l’entité, titre explicite respecté', async ({ page }) => {
  await page.goto('/demo/cards.html?design=standard');
  const card = page.locator('flowio-graph-card');
  const base = { instance: 'unit_a', entities: ['sensor.unit_a_io_wat_tmp'], hours_to_show: 12, chart_type: 'line' };
  const setTitle = (title: string) => page.evaluate((config) => {
    const el = document.querySelector('flowio-graph-card') as HTMLElement & { setConfig: (input: unknown) => void };
    el.setConfig(config);
  }, { ...base, title });
  await setTitle('Graphique');
  await expect(card.locator('.name')).toHaveText('Graphique');
  await setTitle('');
  await expect(card.locator('.name')).toHaveText('Flow.io Waveshare Eau');
});

test('carte graphique : titre vide et plusieurs entités n’affiche aucun titre', async ({ page }) => {
  await page.goto('/demo/cards.html?design=standard');
  const card = page.locator('flowio-graph-card');
  await page.evaluate(() => {
    const el = document.querySelector('flowio-graph-card') as HTMLElement & { setConfig: (input: unknown) => void };
    el.setConfig({ instance: 'unit_a', entities: ['sensor.unit_a_io_wat_tmp', 'sensor.unit_a_io_air_tmp'], hours_to_show: 12, chart_type: 'line', title: '' });
  });
  await expect(card.locator('flowio-graph-chart [data-chart=apexcharts]')).toBeVisible();
  await expect(card.locator('.name')).toHaveCount(0);
  await expect(card.locator('flowio-graph-chart .plot')).toHaveAttribute('aria-label', 'graphique en valeur sans unité.');
  expect(await card.evaluate((el) => (el as HTMLElement).shadowRoot!.textContent)).not.toContain('Graphique');
});
