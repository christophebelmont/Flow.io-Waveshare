import { test, expect } from '@playwright/test';

test('carte unique : éléments, séparateurs, colonnes et logo selon le thème', async ({ page }) => {
  const errors: string[] = [];
  page.on('pageerror', error => errors.push(error.message));
  await page.goto('/demo/cards.html?c=2');
  const card = page.locator('flowio-card');
  await expect(card.locator('flowio-element').first()).toBeVisible();
  await page.locator('#prefix').dispatchEvent('change');
  const logo = card.locator('flowio-element').first().locator('img');
  await expect(logo).toBeVisible();
  const light = await logo.getAttribute('src');
  await expect(card.locator('flowio-element[data-instance]')).toHaveCount(0);
  await expect(card.locator('flowio-element button.gauge').first()).toBeVisible();
  await expect(card.locator('.separator').first()).toBeVisible();
  await page.locator('#theme').click();
  await expect.poll(async () => await logo.getAttribute('src')).not.toBe(light);
  expect(errors).toEqual([]);
});
