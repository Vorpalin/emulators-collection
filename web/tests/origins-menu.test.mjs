import assert from 'node:assert/strict';
import { test } from 'node:test';
import { wrapIndex } from '../src/games/origins/menu.ts';
import { createMemorySaves, summarize } from '../src/games/origins/saves.ts';
import { stringsFor } from '../src/games/origins/strings.ts';

test('the menu selection wraps around', () => {
  assert.equal(wrapIndex(-1, 3), 2);
  assert.equal(wrapIndex(3, 3), 0);
});

test('slots are independent and can be erased', async () => {
  const saves = createMemorySaves();
  await saves.slot(0).write('a');
  assert.equal(await saves.slot(1).read(), null);
  await saves.clear(0);
  assert.equal(await saves.slot(0).read(), null);
});

test('a slot summary survives an unreadable save', () => {
  assert.deepEqual(summarize('{"found":["a","b"],"completed":true}'), {
    found: 2,
    completed: true,
  });
  assert.deepEqual(summarize('nonsense'), { found: 0, completed: false });
});

test('French is used for French locales and English otherwise', () => {
  assert.equal(stringsFor('fr-FR').resume, 'Reprendre');
  assert.equal(stringsFor('de').resume, 'Resume');
});
