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

  assert.match(page, /ec-panel arcade-page-heading/);
  assert.match(page, /ec-notice ec-notice--error/);
  assert.match(page, /ec-button-secondary/);
  assert.match(page, /ec-player-control min-w-\\[34px\\]/);
  assert.match(page, /aria-pressed=\\{active\\}/);
  assert.match(css, /\\.arcade-page-heading/);
  assert.match(css, /html\\[data-theme='light'\\] \\.arcade-page-heading/);
  assert.doesNotMatch(css, /#f3efff|#edf8fb/);
});

test('player errors and save-slot actions use semantic shared treatments', async () => {
  const page = await source('src/pages/PlayerPage.tsx');

  assert.match(page, /ec-notice ec-notice--error/);
  assert.match(page, /ec-button-primary/);
  assert.match(page, /ec-button-secondary/);
  assert.match(page, /ec-button-danger/);
});
