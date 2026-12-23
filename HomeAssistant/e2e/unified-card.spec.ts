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

test('carte unique : un titre général vidé reste vide', async ({ page }) => {
  await page.goto('/demo/cards.html?design=standard');
  const result = await page.evaluate(async () => {
    const hass = (document.querySelector('flowio-filtration-card') as HTMLElement & { hass?: unknown }).hass;
    const editor = document.createElement('flowio-card-editor') as HTMLElement & { setConfig: (input: unknown) => void; hass?: unknown; shadowRoot?: ShadowRoot };
    editor.hass = hass;
    editor.setConfig({ title: 'Flow.io', design: 'standard', columns: 0, sections: [] });
    document.body.append(editor);
    const emitted: Array<Record<string, unknown>> = [];
    editor.addEventListener('config-changed', (event: Event) => emitted.push((event as CustomEvent).detail.config));
    await new Promise(resolve => setTimeout(resolve, 120));
    // L'utilisateur vide le champ « Titre » (contrat `value-changed` de `ha-form`).
    (editor.shadowRoot!.querySelector('ha-form') as HTMLElement).dispatchEvent(new CustomEvent('value-changed', {
      detail: { value: { title: '', columns: '0', design: 'standard' } }
    }));
    await new Promise(resolve => setTimeout(resolve, 120));
    const saved = emitted[emitted.length - 1] ?? {};
    // Home Assistant réinjecte la configuration enregistrée dans l'éditeur.
    editor.setConfig(saved);
    await new Promise(resolve => setTimeout(resolve, 120));
    const form = editor.shadowRoot!.querySelector('ha-form') as HTMLElement & { data?: { title?: string } };
    return { savedHasTitle: 'title' in saved, savedTitle: saved.title, field: form.data?.title };
  });
  expect(result.savedHasTitle).toBe(false);
  expect(result.savedTitle).toBeUndefined();
  expect(result.field ?? '').toBe('');
});

test('carte unique : un titre vidé retire l’en-tête sans le réécrire', async ({ page }) => {
  await page.goto('/demo/cards.html?design=standard');
  const card = page.locator('flowio-card');
  await expect(card.locator('.root > h2.title')).toHaveText('Flow.io');
  await page.evaluate(() => {
    const element = document.querySelector('flowio-card') as HTMLElement & { config?: Record<string, unknown>; setConfig: (input: unknown) => void };
    element.setConfig({ ...element.config, title: '' });
  });
  await expect(card.locator('.root > h2.title')).toHaveCount(0);
  await page.evaluate(() => {
    const element = document.querySelector('flowio-card') as HTMLElement & { config?: Record<string, unknown>; setConfig: (input: unknown) => void };
    element.setConfig(element.config);
  });
  await expect(card.locator('.root > h2.title')).toHaveCount(0);
});
