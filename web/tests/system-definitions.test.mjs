import assert from 'node:assert/strict';
import test from 'node:test';
import { SYSTEMS, detectSystem } from '../src/emulator/systems.ts';

test('all supported systems define a positive frame rate', () => {
  for (const system of Object.values(SYSTEMS)) {
    assert.ok(Number.isFinite(system.frameRate) && system.frameRate > 0, system.id);
  }
});

test('unambiguous ROM extensions are detected', () => {
  assert.equal(detectSystem('game.gb'), 'gameboy');
  assert.equal(detectSystem('game.a26'), 'atari2600');
  assert.equal(detectSystem('game.md'), 'megadrive');
});

test('ambiguous .bin ROM extensions require an explicit system choice', () => {
  assert.equal(detectSystem('game.bin'), null);
});
