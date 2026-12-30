import assert from 'node:assert/strict';
import { test } from 'node:test';
import { createScenery } from '../src/games/origins/scenery.ts';
import { SPIRIT_ARTWORK_URL, SPRITE_SIZE, verticalOffset } from '../src/games/origins/spirit.ts';

test('the Digital Spirit uses the official master artwork at the Origins sprite size', () => {
  assert.match(SPIRIT_ARTWORK_URL, /brand\/mascot\/mascot-master\.svg$/);
  assert.equal(SPRITE_SIZE, 24);
});

test('locomotion offsets remain restrained and do not alter the official silhouette', () => {
  assert.equal(verticalOffset('jump', 100), -0.5);
  assert.equal(verticalOffset('fall', 100), 0.5);
  assert.equal(verticalOffset('land', 100), 0);
  assert.equal(verticalOffset('death', 100), 0);
  assert.ok(Math.abs(verticalOffset('idle', 1_000)) <= 0.6);
  assert.ok(Math.abs(verticalOffset('run', 1_000)) <= 0.8);
});

test('both worlds have their own look and the art is deterministic', () => {
  assert.notDeepEqual(createScenery('dormant').top, createScenery('awake').top);
  assert.deepEqual(createScenery('awake'), createScenery('awake'));
});
