import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { fileURLToPath } from 'node:url';
import { dirname, resolve } from 'node:path';
import test from 'node:test';

const root = resolve(dirname(fileURLToPath(import.meta.url)), '..');

test('Origins renders only approved Digital Spirit expression artwork', async () => {
  const spirit = await readFile(resolve(root, 'src/games/origins/spirit.ts'), 'utf8');
  const renderer = await readFile(resolve(root, 'src/games/origins/renderer.ts'), 'utf8');

  assert.match(spirit, /brand\/mascot\/mascot-master\.svg/);
  assert.match(spirit, /loadSpiritArtwork/);
  for (const pose of ['neutral', 'exploring', 'celebrating', 'resting']) {
    assert.match(spirit, new RegExp(`${pose}: \\{`), `defines the official ${pose} pose`);
  }
  assert.match(spirit, /interpolateSpiritPose/);
  assert.doesNotMatch(spirit, /OUTLINE|insideOutline|function draw\(/);
  for (const expression of ['curious', 'focused', 'mischievous', 'sad', 'sleepy']) {
    assert.ok(
      spirit.includes(`mascot-${expression}.svg`),
      `loads the official ${expression} asset`,
    );
  }
  assert.match(renderer, /loadSpiritArtwork\(\)/);
  assert.match(renderer, /spiritArtwork\?\.\[presentation\.expression\]/);
  assert.match(renderer, /interpolateSpiritPose/);
  assert.match(renderer, /context\.rotate\(pose\.rotation\)/);
  assert.match(renderer, /context\.drawImage\(expressionArtwork, x, y, SPRITE_SIZE, SPRITE_SIZE\)/);
  assert.doesNotMatch(renderer, /context\.scale\(-1, 1\)/);
});

test('the game session waits for official mascot artwork before rendering', async () => {
  const session = await readFile(resolve(root, 'src/games/origins/originsSession.ts'), 'utf8');
  const preview = await readFile(resolve(root, 'src/games/origins/preview.ts'), 'utf8');

  assert.match(session, /await renderer\.ready/);
  assert.match(preview, /ready: renderer\.ready/);
  assert.match(preview, /renderer\.onEvent\(event\)/);
});
