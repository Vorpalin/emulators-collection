import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { fileURLToPath } from 'node:url';
import { dirname, resolve } from 'node:path';
import test from 'node:test';

const root = resolve(dirname(fileURLToPath(import.meta.url)), '..');

test('world objects receive restrained ASCII signatures without replacing pixel art', async () => {
  const renderer = await readFile(resolve(root, 'src/games/origins/renderer.ts'), 'utf8');
  assert.match(renderer, /function drawAsciiSignature\(/);
  assert.match(renderer, /discovery: \{ rows:/);
  assert.match(renderer, /checkpoint: \{ rows:/);
  assert.match(renderer, /exit: \{ rows:/);
  assert.match(renderer, /corrupted: \{ rows:/);
  assert.match(renderer, /drawEntity\(entity, worldState, x, y\);\s*drawAsciiSignature\(entity, x, y, tick\);/);
  assert.match(renderer, /if \(reducedMotion\(\)\) return;/);
  assert.match(renderer, /entity\.collected/);
  assert.match(renderer, /context\.fillText\(line, centerX/);
});


test('world switching reconstructs the new state with a reduced-motion-safe ASCII pass', async () => {
  const renderer = await readFile(resolve(root, 'src/games/origins/renderer.ts'), 'utf8');
  assert.match(renderer, /function drawAsciiWorldTransition\(/);
  assert.match(renderer, /const transitionAge = tick - switchedAt/);
  assert.match(renderer, /drawAsciiWorldTransition\(transitionAge, transitionFrom, worldState\)/);
  assert.match(renderer, /const glyphs = \['0', '1', '<', '>', '\/', '\\\\\\\\', '\\|'/);
  assert.match(renderer, /const drift = \(1 - progress\)/);
  assert.match(renderer, /PALETTES\[from\]\.edge/);
  assert.match(renderer, /transitionAge < SWITCH_TICKS && !reducedMotion\(\)/);
});
