import { expect, test } from '@playwright/test';

test('diagnostics système et réseau, avec signal Wi-Fi seulement si disponible', async ({ page }) => {
  await page.setViewportSize({ width: 390, height: 900 });
  await page.goto('/demo/');

  const header = page.locator('flowio-header-status');
  await expect(header.getByRole('button', { name: 'Système' })).toHaveCount(0);

  await page.evaluate(() => {
    const demo = (window as any).demo;
    Object.assign(demo.hass.states, {
      'sensor.unit_a_wifi_ip': { state: '192.0.2.10', attributes: { icon: 'mdi:ip-network' } },
      'sensor.unit_a_wifi_rssi': { state: '-61', attributes: { unit_of_measurement: 'dBm', icon: 'mdi:wifi-strength-2' } },
      'sensor.unit_a_sys_upt_mn': { state: '120', attributes: { unit_of_measurement: 'min', icon: 'mdi:timer-outline' } },
      'sensor.unit_a_sys_hp_free': { state: '64000', attributes: { unit_of_measurement: 'bytes' } },
      'sensor.unit_a_io_voltage': { state: '230', attributes: { unit_of_measurement: 'V', icon: 'mdi:flash' } },
      'sensor.unit_a_io_current': { state: '12.5', attributes: { unit_of_measurement: 'A', icon: 'mdi:current-ac' } }
    });
    demo.config.display.information = [...demo.config.display.information, 'network', 'system'];
    demo.apply();
  });

  const trigger = header.getByRole('button', { name: 'Système' });
  const triggerHost = header.locator('button.information-trigger:visible');
  const dialog = header.locator('ha-dialog.information-dialog');
  await expect(trigger).toBeVisible();
  await expect(trigger).toBeEnabled();
  await expect(triggerHost).toHaveAttribute('title', 'Système');
  const icon = triggerHost.locator('ha-icon');
  await expect(icon).toHaveAttribute('icon', 'mdi:information-outline');
  await expect(triggerHost).toHaveCSS('width', '44px');
  await expect(triggerHost).toHaveCSS('height', '44px');
  await expect(icon).toHaveCSS('--mdc-icon-size', '18px');
  await expect(triggerHost).toHaveCSS('animation-name', 'none');
  await expect(triggerHost).toHaveCSS('transition-property', 'background-color, color');
  const lightColor = await triggerHost.evaluate(element => getComputedStyle(element).color);
  await page.locator('#theme').click();
  await expect.poll(() => triggerHost.evaluate(element => getComputedStyle(element).color)).not.toBe(lightColor);
  await page.locator('#theme').click();
  await expect(trigger).toHaveText('');
  const heading = header.locator('hui-heading-card');
  await expect(heading.locator('button.information-trigger')).toHaveCount(0);
  expect(await triggerHost.evaluate(element => (element.getRootNode() as ShadowRoot).host.localName)).toBe('flowio-header-status');
  const triggerBox = (await triggerHost.boundingBox())!;
  const headerBox = (await header.boundingBox())!;
  expect(triggerBox.x).toBeGreaterThanOrEqual(headerBox.x);
  expect(triggerBox.x + triggerBox.width).toBeLessThanOrEqual(headerBox.x + headerBox.width + 1);
  await expect(dialog).toHaveJSProperty('open', false);
  await expect(page.locator('flowio-firmware-panel [data-panel=network]')).toHaveCount(0);
  await trigger.click();
  await expect(dialog).toHaveJSProperty('open', true);
  await expect(dialog.locator('[data-group=network]')).toContainText('192.0.2.10');
  await expect(dialog.locator('[data-group=network] h3')).toContainText('Réseau');
  await expect(dialog.locator('[data-entity="sensor.unit_a_wifi_ip"] ha-icon')).toHaveJSProperty('icon', 'mdi:ip-network');
  await expect(dialog.locator('[data-entity="sensor.unit_a_wifi_rssi"] ha-icon')).toHaveJSProperty('icon', 'mdi:wifi-strength-2');
  await expect(dialog.locator('[data-group=network]')).toContainText('Adresse MAC');
  await expect(dialog.locator('[data-group=network]')).toContainText('Entité absente');
  await expect(dialog.locator('[data-group=system]')).toContainText('120');
  await expect(dialog.locator('[data-group=system]')).toContainText('64000');
  const power = dialog.locator('[data-group=power]');
  await expect(power.locator('h3')).toContainText('Alimentation');
  await expect(power.locator('[data-entity="sensor.unit_a_io_voltage"]')).toContainText('Tension');
  await expect(power.locator('[data-entity="sensor.unit_a_io_voltage"]')).toContainText('230 V');
  await expect(power.locator('[data-entity="sensor.unit_a_io_voltage"] ha-icon')).toHaveJSProperty('icon', 'mdi:flash');
  await expect(power.locator('[data-entity="sensor.unit_a_io_current"]')).toContainText('Courant');
  await expect(power.locator('[data-entity="sensor.unit_a_io_current"]')).toContainText('12.5 A');
  await expect(power.locator('[data-entity="sensor.unit_a_io_current"] ha-icon')).toHaveJSProperty('icon', 'mdi:current-ac');
  await dialog.locator('[data-entity="sensor.unit_a_wifi_ip"]').click();
  await expect(page.locator('#events')).toContainText('sensor.unit_a_wifi_ip');
  await page.keyboard.press('Escape');
  await expect(dialog).toHaveJSProperty('open', false);
  expect(await page.locator('flowio-pool-card .hero').evaluate(element => element.scrollWidth > element.clientWidth + 1)).toBe(false);
});

test('masque la ligne de signal Wi-Fi lorsque sa valeur est absente', async ({ page }) => {
  await page.goto('/demo/');
  await page.evaluate(() => {
    const demo = (window as any).demo;
    delete demo.hass.states['sensor.unit_a_wifi_rssi'];
    demo.hass.states['sensor.unit_a_wifi_ip'] = { state: '192.0.2.10', attributes: {} };
    demo.config.display.information = ['network', 'diagnostics'];
    demo.apply();
  });

  const header = page.locator('flowio-header-status');
  await header.getByRole('button', { name: 'Système' }).click();
  const network = header.locator('ha-dialog.information-dialog [data-group=network]');
  await expect(network).toBeVisible();
  await expect(network.locator('h3')).toHaveText('Réseau');
  await expect(network).toContainText('192.0.2.10');
  await expect(network.locator('[data-entity="sensor.unit_a_wifi_rssi"]')).toHaveCount(0);
  await expect(network).not.toContainText('Signal Wi-Fi');
  await expect(header.locator('ha-dialog.information-dialog')).toHaveJSProperty('heading', 'État système et réseau');
  await expect(page.locator('flowio-pool-card')).not.toContainText('Signal Wi-Fi');
  await page.evaluate(() => {
    const demo = (window as any).demo;
    demo.hass.states['sensor.unit_a_wifi_rssi'] = { state: 'unavailable', attributes: {} };
    demo.apply();
  });
  await expect(network.locator('[data-entity="sensor.unit_a_wifi_rssi"]')).toHaveCount(0);
});

test.describe('bouton système tactile', () => {
  test.use({ hasTouch: true, viewport: { width: 390, height: 900 } });

  test('ouvre la popup par tap après les changements mobile et desktop', async ({ page }) => {
    await page.goto('/demo/');
    await page.evaluate(() => {
      const demo = (window as any).demo;
      demo.config.display.information = ['network', 'system'];
      demo.apply();
    });

    const header = page.locator('flowio-header-status');
    const heading = header.locator('hui-heading-card');
    const trigger = header.locator('button.information-trigger:visible');
    const dialog = header.locator('ha-dialog.information-dialog');
    for (const width of [390, 1000, 390]) {
      await page.setViewportSize({ width, height: 900 });
      await expect(trigger).toHaveCount(1);
      await expect(trigger).toBeEnabled();
      if (width < 700) {
        await expect(heading.locator('button.information-trigger')).toHaveCount(0);
        expect(await trigger.evaluate(element => (element.getRootNode() as ShadowRoot).host.localName)).toBe('flowio-header-status');
      } else {
        await expect(heading.locator('button.information-trigger')).toBeVisible();
        expect(await trigger.evaluate(element => element.previousElementSibling instanceof HTMLHeadingElement)).toBe(true);
      }
      await trigger.tap();
      await expect(dialog).toHaveJSProperty('open', true);
      await dialog.locator('ha-button.close').tap();
      await expect(dialog).toHaveJSProperty('open', false);
    }
  });

  test('conserve le bouton de secours si le titre natif est introuvable sur desktop', async ({ page }) => {
    await page.setViewportSize({ width: 1000, height: 900 });
    await page.goto('/demo/');
    await page.evaluate(() => {
      const demo = (window as any).demo;
      demo.config.display.information = ['system'];
      demo.apply();
    });
    const header = page.locator('flowio-header-status');
    const heading = header.locator('hui-heading-card');
    await expect(heading.locator('button.information-trigger')).toBeVisible();
    await heading.locator('h2').evaluate(element => element.remove());
    await expect(heading.locator('button.information-trigger')).toHaveCount(0);
    const trigger = header.locator('button.information-trigger:visible');
    await expect(trigger).toHaveCount(1);
    expect(await trigger.evaluate(element => (element.getRootNode() as ShadowRoot).host.localName)).toBe('flowio-header-status');
    await trigger.tap();
    await expect(header.locator('ha-dialog.information-dialog')).toHaveJSProperty('open', true);
  });
});
