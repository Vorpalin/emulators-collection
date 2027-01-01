import assert from 'node:assert/strict';
import test from 'node:test';
import { SYSTEMS, detectSystem } from '../src/emulator/systems.ts';

test('all supported systems define a positive frame rate', () => {
  for (const system of Object.values(SYSTEMS)) {
    assert.ok(Number.isFinite(system.frameRate) && system.frameRate > 0, system.id);
  }
});

test('display options are declared by the systems that support them', () => {
  assert.deepEqual(
    SYSTEMS.nes.aspectRatios?.map((option) => option.value),
    ['8:7', '4:3'],
  );
  assert.deepEqual(
    SYSTEMS.gameboy.palettes?.map((palette) => palette.value),
    ['gb-green', 'gb-gray', 'gb-blue'],
  );
  assert.equal(SYSTEMS.chip8.aspectRatios, undefined);
  assert.equal(SYSTEMS.chip8.palettes, undefined);
});

test('unambiguous ROM extensions are detected', () => {
  assert.equal(detectSystem('game.gb'), 'gameboy');
  assert.equal(detectSystem('game.a26'), 'atari2600');
  assert.equal(detectSystem('game.md'), 'megadrive');
});

test('ambiguous .bin ROM extensions require an explicit system choice', () => {
  assert.equal(detectSystem('game.bin'), null);
});
test('Nintendo DS exposes two 4:3 displays and the native touch screen', () => {
  assert.equal(SYSTEMS.nds.displayCount, 2);
  assert.equal(SYSTEMS.nds.displayAspect, 4 / 3);
  assert.ok(SYSTEMS.nds.extensions.includes('.nds'));
  assert.deepEqual(
    SYSTEMS.nds.actions.map((action) => action.key),
    [0, 1, 2, 3, 4, 5, 6, 7, 8, 9],
  );
});
