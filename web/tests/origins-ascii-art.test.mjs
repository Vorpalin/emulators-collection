import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { fileURLToPath } from 'node:url';
import { dirname, resolve } from 'node:path';
import test from 'node:test';

const root = resolve(dirname(fileURLToPath(import.meta.url)), '..');

test('the playable environment is rendered on a dedicated ASCII character grid', async () => {
  const renderer = await readFile(resolve(root, 'src/games/origins/renderer.ts'), 'utf8');
  const ascii = await readFile(resolve(root, 'src/games/origins/asciiWorld.ts'), 'utf8');

  assert.match(renderer, /import \{ drawAsciiWorld \} from '\.\/asciiWorld\.ts'/);
  assert.match(
    renderer,
    /drawAsciiWorld\(context, snapshot, \{ x: cameraX, y: cameraY \}, reducedMotion\(\)\)/,
  );
  assert.match(ascii, /ASCII_CELL_WIDTH = 6/);
  assert.match(ascii, /ASCII_CELL_HEIGHT = 8/);
  assert.match(ascii, /function drawPlatform\(/);
  assert.match(ascii, /entity\.type === 'one-way'/);
  assert.match(ascii, /entity\.type === 'spikes'/);
  assert.match(ascii, /entity\.type === 'corrupted'/);
  assert.match(ascii, /case 'discovery'/);
  assert.match(ascii, /case 'checkpoint'/);
  assert.match(ascii, /case 'exit'/);
  assert.match(ascii, /function drawSky\(/);
  assert.match(ascii, /context\.fillText\(text,/);
  assert.doesNotMatch(ascii, /drawImage\(/);
});

test('ASCII scenery distinguishes Dormant and Awake and respects reduced motion', async () => {
  const ascii = await readFile(resolve(root, 'src/games/origins/asciiWorld.ts'), 'utf8');
  assert.match(ascii, /state === 'awake'/);
  assert.match(ascii, /state === 'dormant'/);
  assert.match(ascii, /reducedMotion \|\| tick % 4 === 0/);
  assert.match(ascii, /PALETTES\[state\]/);
});

test('world switching reconstructs the new state with an ASCII glyph transition', async () => {
  const renderer = await readFile(resolve(root, 'src/games/origins/renderer.ts'), 'utf8');
  assert.match(renderer, /function drawAsciiWorldTransition\(/);
  assert.match(renderer, /const transitionAge = tick - switchedAt/);
  assert.match(renderer, /drawAsciiWorldTransition\(transitionAge, transitionFrom, worldState\)/);
  assert.match(renderer, /const glyphs = \['0', '1', '<', '>',/);
  assert.match(renderer, /const drift = \(1 - progress\)/);
  assert.match(renderer, /PALETTES\[from\]\.edge/);
  assert.match(renderer, /transitionAge < SWITCH_TICKS && !reducedMotion\(\)/);
});
