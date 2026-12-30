import assert from 'node:assert/strict';
import { test } from 'node:test';
import { createMemorySaves } from '../src/games/origins/saves.ts';

test('spirit intensity is stored alongside save progress and survives progress writes', async () => {
  const saves = createMemorySaves();
  const slot = saves.slot(0);

  assert.equal(await slot.readSpiritIntensity(), null);
  await slot.writeSpiritIntensity('expressive');
  await slot.write('{"found":["fragment-1"]}');

  assert.equal(await slot.read(), '{"found":["fragment-1"]}');
  assert.equal(await slot.readSpiritIntensity(), 'expressive');
});

test('clearing a save also clears its per-save presentation override', async () => {
  const saves = createMemorySaves();
  const slot = saves.slot(1);

  await slot.write('{"found":[]}');
  await slot.writeSpiritIntensity('discreet');
  await saves.clear(1);

  assert.equal(await saves.slot(1).read(), null);
  assert.equal(await saves.slot(1).readSpiritIntensity(), null);
});

test('a save can inherit the global preference by clearing its override', async () => {
  const saves = createMemorySaves();
  const slot = saves.slot(2);

  await slot.writeSpiritIntensity('expressive');
  await slot.writeSpiritIntensity(null);

  assert.equal(await slot.readSpiritIntensity(), null);
});
