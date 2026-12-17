import assert from 'node:assert/strict';
import test from 'node:test';
import { GAMEPAD_MAPPINGS, readGamepadActions } from '../src/emulator/gamepad.ts';

test('gamepad polling safely returns no actions when navigator is unavailable', () => {
  const descriptor = Object.getOwnPropertyDescriptor(globalThis, 'navigator');
  try {
    delete globalThis.navigator;
    assert.deepEqual([...readGamepadActions(GAMEPAD_MAPPINGS.gameboy)], []);
  } finally {
    if (descriptor) Object.defineProperty(globalThis, 'navigator', descriptor);
  }
});
