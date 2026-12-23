import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { fileURLToPath } from 'node:url';
import { dirname, resolve } from 'node:path';
import test from 'node:test';

const root = resolve(dirname(fileURLToPath(import.meta.url)), '..');

async function source(path) {
  return readFile(resolve(root, path), 'utf8');
}

async function playerSource() {
  const files = [
    'src/pages/PlayerPage.tsx',
    'src/components/player/GameScreen.tsx',
    'src/components/player/PlayerControlBar.tsx',
    'src/components/player/SaveSlotDialog.tsx',
  ];
  return (await Promise.all(files.map(source))).join('\n');
}

test('controls page uses shared brand surfaces and accessible active key states', async () => {
  const page = await source('src/pages/ControlsPage.tsx');
  const css = await source('src/index.css');
  const controller = await source('src/components/ControllerLayout.tsx');

  assert.ok(page.includes('ec-panel controls-page-heading'));
  assert.ok(page.includes('controls-system-button'));
  assert.ok(!page.includes('text-teal-300') && !page.includes('bg-teal-500'));
  assert.ok(page.includes('ec-notice ec-notice--error'));
  assert.ok(page.includes('ec-button-secondary'));
  assert.ok(page.includes('ec-player-control min-w-[34px]'));
  assert.ok(page.includes('aria-pressed={active}'));
  assert.ok(css.includes('.controls-page-heading'));
  assert.ok(css.includes('.controls-system-button.is-active'));
  assert.ok(css.includes(".controller-control[aria-pressed='true']"));
  assert.ok(css.includes("html[data-theme='light'] .controls-page .controller-control"));
  assert.ok(css.includes('.controls-page button.controls-system-button[aria-pressed='));
  assert.ok(controller.includes('controller-keycap-active'));
  assert.ok(!controller.includes('emerald-') && !controller.includes('bg-slate-800'));
  assert.ok(!css.includes('#f3efff') && !css.includes('#edf8fb'));
});

test('player errors and save-slot actions use semantic shared treatments', async () => {
  const page = await playerSource();

  assert.ok(page.includes('ec-notice ec-notice--error'));
  assert.ok(page.includes('ec-button-primary'));
  assert.ok(page.includes('ec-button-secondary'));
  assert.ok(page.includes('ec-button-danger'));
});
