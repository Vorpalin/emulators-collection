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
