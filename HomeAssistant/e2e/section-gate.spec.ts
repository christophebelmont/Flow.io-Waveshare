import { test, expect } from '@playwright/test';

test('carte utilisée seule : avis d’obsolescence à la place du contenu', async ({ page }) => {
  await page.goto('/demo/cards.html?design=standard');
  // La démo marque ses cartes comme sections : le contenu est rendu normalement.
  await expect(page.locator('main flowio-filtration-card flowio-obsolete-notice')).toHaveCount(0);
  await page.evaluate(() => {
    const source = document.querySelector('main flowio-filtration-card') as HTMLElement & { hass?: unknown };
    const card = document.createElement('flowio-filtration-card') as HTMLElement & { setConfig: (config: unknown) => void; hass?: unknown };
    card.setConfig({ instance: 'unit_a' });
    card.hass = source.hass;
    document.body.append(card);
  });
  const standalone = page.locator('body > flowio-filtration-card:not([data-flowio-section])');
  await expect(standalone.locator('flowio-obsolete-notice')).toHaveCount(1);
  await expect(standalone.locator('flowio-obsolete-notice')).toContainText('n’est plus proposée seule');
  await expect(standalone.locator('flowio-machine')).toHaveCount(0);
});
