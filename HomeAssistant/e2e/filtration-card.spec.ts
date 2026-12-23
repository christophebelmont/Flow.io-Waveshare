import { test, expect } from '@playwright/test';

test('carte filtration : la pompe animée s’affiche par défaut et se masque par configuration', async ({ page }) => {
  await page.goto('/demo/cards.html?design=standard');
  const card = page.locator('main flowio-filtration-card');
  await expect(card.locator('flowio-machine')).toHaveCount(1);
  await page.evaluate(() => {
    const el = document.querySelector('main flowio-filtration-card') as HTMLElement & { config?: Record<string, unknown>; setConfig: (config: unknown) => void };
    el.setConfig({ ...el.config, show_pump: false });
  });
  await expect(card.locator('flowio-machine')).toHaveCount(0);
  await page.evaluate(() => {
    const el = document.querySelector('main flowio-filtration-card') as HTMLElement & { config?: Record<string, unknown>; setConfig: (config: unknown) => void };
    el.setConfig({ ...el.config, show_pump: true });
  });
  await expect(card.locator('flowio-machine')).toHaveCount(1);
});
