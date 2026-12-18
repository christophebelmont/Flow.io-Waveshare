import { readFileSync } from 'node:fs';
import { expect, it } from 'vitest';
import { CARDS_VERSION } from '../src/version';

it('la version affichée suit celle du paquet', () => {
  const pkg = JSON.parse(readFileSync(new URL('../package.json', import.meta.url), 'utf8'));
  expect(CARDS_VERSION).toBe(pkg.version);
});
