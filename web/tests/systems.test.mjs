import assert from 'node:assert/strict';
import test from 'node:test';

import {
  ACCEPTED_EXTENSIONS,
  SYSTEMS,
  SYSTEM_LIST,
  detectSystem,
} from '../src/emulator/systems.ts';

test('detectSystem is case-insensitive for unambiguous extensions', () => {
  const owners = new Map();
  for (const system of SYSTEM_LIST) {
    for (const extension of system.extensions) {
      owners.set(
        extension.toLowerCase(),
        [...(owners.get(extension.toLowerCase()) ?? []), system.id],
      );
    }
  }

  for (const [extension, systems] of owners) {
    const expected = systems.length === 1 ? systems[0] : null;
    assert.equal(detectSystem(`game${extension.toUpperCase()}`), expected);
  }
});

test('ambiguous .bin files require the user to select a system', () => {
  assert.equal(detectSystem('game.bin'), null);
});

test('unsupported extensions are rejected', () => {
  assert.equal(detectSystem('game.zip'), null);
  assert.equal(detectSystem('game.rom'), null);
  assert.equal(detectSystem('no-extension'), null);
});

test('the accepted extension list is derived from all system definitions', () => {
  const expected = SYSTEM_LIST.flatMap((system) => system.extensions).join(',');
  assert.equal(ACCEPTED_EXTENSIONS, expected);
});

test('Game Boy and NES defaults keep A/B on the non-conflicting K/L keys', () => {
  for (const id of ['gameboy', 'nes']) {
    assert.equal(SYSTEMS[id].defaultBindings.A, 'KeyK');
    assert.equal(SYSTEMS[id].defaultBindings.B, 'KeyL');
  }
});

test('every system definition is keyed by its own identifier', () => {
  for (const [id, system] of Object.entries(SYSTEMS)) {
    assert.equal(system.id, id);
    assert.ok(system.label.length > 0);
    assert.ok(system.extensions.length > 0);
  }
});
