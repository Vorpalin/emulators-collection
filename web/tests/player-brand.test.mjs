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

test('player toolbar and save dialogs use shared brand primitives', async () => {
  const player = await playerSource();
  const css = await source('src/index.css');

  for (const primitive of ['ec-player-control', 'ec-player-dialog', 'ec-player-range']) {
    assert.ok(player.includes(primitive), 'player uses ' + primitive);
    assert.ok(css.includes('.' + primitive), primitive + ' is defined');
  }

  assert.match(player, /aria-pressed=\{fastForward\}/, 'fast-forward exposes its active state');
  assert.match(player, /aria-pressed=\{paused\}/, 'pause exposes its active state');
  assert.match(player, /<SaveSlotList/, 'save slots are listed with their thumbnails');
  assert.match(player, /aria-haspopup="dialog"/, 'every layout opens the same save dialog');
  assert.match(
    player,
    /immersive \? 'hidden' : ''/,
    'immersive toolbar hides the volume slider to preserve room for display and fullscreen controls',
  );
});

test('display settings and controller surfaces use semantic player styles', async () => {
  const display = await source('src/components/DisplayPanel.tsx');
  const controller = await source('src/components/ControllerLayout.tsx');
  const touch = await source('src/components/TouchControls.tsx');
  const css = await source('src/index.css');

  assert.match(display, /ec-player-panel/, 'display settings use the shared panel surface');
  assert.match(display, /ec-field/, 'display selectors use shared fields');
  assert.match(
    display,
    /absolute inset-x-2 top-2 z-50 mx-auto max-h-\[80%\] max-w-md/,
    'touch display panel stays centered and clear of side controls',
  );
  assert.equal((display.match(/accent-\[var\(--ec-primary\)\]/g) ?? []).length, 5);
  assert.match(controller, /ec-player-well/, 'desktop controller uses the shared inset surface');
  assert.match(touch, /ec-touch-button/, 'touch controls use the tactile button primitive');
  assert.match(css, /\.ec-touch-button\[aria-pressed='true'\]/);
  assert.match(css, /@media \(prefers-reduced-motion: reduce\)/);
});

test('player controls expose visible focus and disabled states', async () => {
  const css = await source('src/index.css');
  assert.match(css, /\.ec-player-control:focus-visible/);
  assert.match(css, /\.ec-player-control:disabled/);
});
