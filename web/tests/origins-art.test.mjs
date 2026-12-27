import assert from 'node:assert/strict';
import { test } from 'node:test';
import { createScenery } from '../src/games/origins/scenery.ts';
import { SPIRIT_ANIMATIONS, frameIndex } from '../src/games/origins/spirit.ts';

test('the spirit has the frames of the specification, standing on the sprite bottom', () => {
  const counts = Object.values(SPIRIT_ANIMATIONS).map(({ frames }) => frames.length);
  assert.deepEqual(counts, [4, 6, 2, 2, 2, 6]);
  for (const frame of SPIRIT_ANIMATIONS.idle.frames) {
    const lastRows = frame.pixels.slice(21 * frame.width, 23 * frame.width);
    assert.ok(lastRows.some(Boolean));
  }
});

test('looping animations wrap and the others hold their last frame', () => {
  assert.equal(frameIndex('idle', 40), 0);
  assert.equal(frameIndex('death', 600), 5);
});

test('both worlds have their own look and the art is deterministic', () => {
  assert.notDeepEqual(createScenery('dormant').top, createScenery('awake').top);
  assert.deepEqual(createScenery('awake'), createScenery('awake'));
});
