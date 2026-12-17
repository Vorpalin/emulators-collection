import assert from 'node:assert/strict';
import test from 'node:test';
import { GAMEPAD_MAPPINGS, readGamepadActions } from '../src/emulator/gamepadMapping.ts';

const originalNavigator = Object.getOwnPropertyDescriptor(globalThis, 'navigator');
function setPads(pads) {
  Object.defineProperty(globalThis, 'navigator', {
    configurable: true,
    value: { getGamepads: () => pads },
  });
}
function pad({ buttons = [], axes = [0, 0], connected = true } = {}) {
  return {
    connected,
    axes,
    buttons: Array.from({ length: 16 }, (_, index) => ({ pressed: buttons.includes(index) })),
  };
}
test.afterEach(() => {
  if (originalNavigator) Object.defineProperty(globalThis, 'navigator', originalNavigator);
  else delete globalThis.navigator;
});

test('Game Boy and NES share the non-conflicting face-button mapping', () => {
  for (const system of ['gameboy', 'nes']) {
    assert.deepEqual(GAMEPAD_MAPPINGS[system].buttons.A, [1, 3]);
    assert.deepEqual(GAMEPAD_MAPPINGS[system].buttons.B, [0, 2]);
  }
});

test('digital buttons and D-pad produce the mapped actions', () => {
  setPads([pad({ buttons: [1, 12, 15] })]);
  const actions = readGamepadActions(GAMEPAD_MAPPINGS.gameboy);
  assert.ok(actions.has('A'));
  assert.ok(actions.has('UP'));
  assert.ok(actions.has('RIGHT'));
});

test('analog stick uses a deadzone and ignores disconnected pads', () => {
  setPads([pad({ axes: [0.2, -0.2] }), pad({ axes: [-0.9, 0], connected: false })]);
  assert.deepEqual([...readGamepadActions(GAMEPAD_MAPPINGS.nes)], []);
  setPads([pad({ axes: [-0.8, 0.8] })]);
  const actions = readGamepadActions(GAMEPAD_MAPPINGS.nes);
  assert.ok(actions.has('LEFT'));
  assert.ok(actions.has('DOWN'));
});

test('missing Gamepad API is handled without throwing', () => {
  setPads([]);
  Object.defineProperty(globalThis.navigator, 'getGamepads', { value: undefined });
  assert.deepEqual([...readGamepadActions(GAMEPAD_MAPPINGS.atari2600)], []);
});
