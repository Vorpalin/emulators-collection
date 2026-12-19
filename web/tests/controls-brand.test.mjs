import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { fileURLToPath } from 'node:url';
import { dirname, resolve } from 'node:path';
import test from 'node:test';

const root = resolve(dirname(fileURLToPath(import.meta.url)), '..');

async function source(path) {
  return readFile(resolve(root, path), 'utf8');
}

test('controls page uses shared brand surfaces and accessible active key states', async () => {
  const page = await source('src/pages/ControlsPage.tsx');
  const css = await source('src/index.css');

  assert.ok(page.includes('ec-panel arcade-page-heading'));
  assert.ok(page.includes('ec-notice ec-notice--error'));
  assert.ok(page.includes('ec-button-secondary'));
  assert.ok(page.includes('ec-player-control min-w-[34px]'));
  assert.ok(page.includes('aria-pressed={active}'));
  assert.ok(css.includes('.arcade-page-heading'));
  assert.ok(css.includes("html[data-theme='light'] .arcade-page-heading"));
  assert.ok(!css.includes('#f3efff') && !css.includes('#edf8fb'));
});

test('player errors and save-slot actions use semantic shared treatments', async () => {
  const page = await source('src/pages/PlayerPage.tsx');

  assert.ok(page.includes('ec-notice ec-notice--error'));
  assert.ok(page.includes('ec-button-primary'));
  assert.ok(page.includes('ec-button-secondary'));
  assert.ok(page.includes('ec-button-danger'));
});
