import assert from 'node:assert/strict';
import test from 'node:test';
import { SYSTEMS, SYSTEM_LIST, detectSystem } from '../src/emulator/systems.ts';

test('system action identifiers are unique and have valid numeric keys', () => {
  for (const system of SYSTEM_LIST) {
    const ids = system.actions.map((action) => action.id);
    assert.equal(new Set(ids).size, ids.length, system.id);
    for (const action of system.actions) {
      assert.ok(action.id.length > 0, system.id);
      assert.ok(action.label.length > 0, system.id);
      assert.ok(Number.isInteger(action.key) && action.key >= 0, system.id);
    }
  }
});

test('default bindings only target declared actions and contain valid key codes', () => {
  for (const system of SYSTEM_LIST) {
    const actionIds = new Set(system.actions.map((action) => action.id));
    for (const [actionId, binding] of Object.entries(system.defaultBindings)) {
      assert.ok(actionIds.has(actionId), `${system.id}: undeclared action ${actionId}`);
      const codes = Array.isArray(binding) ? binding : [binding];
      assert.ok(codes.length > 0, `${system.id}: empty binding ${actionId}`);
      assert.ok(codes.every((code) => typeof code === 'string' && code.length > 0));
    }
  }
});

test('extensions resolve only when they identify a single owning system', () => {
  const owners = new Map();
  for (const system of SYSTEM_LIST) {
    for (const extension of system.extensions) {
      assert.ok(extension.startsWith('.'));
      const key = extension.toLowerCase();
      owners.set(key, [...(owners.get(key) ?? []), system.id]);
    }
  }

  for (const [extension, systems] of owners) {
    const expected = systems.length === 1 ? systems[0] : null;
    assert.equal(detectSystem(`fixture${extension.toUpperCase()}`), expected, extension);
  }
  assert.deepEqual(Object.keys(SYSTEMS).sort(), SYSTEM_LIST.map((s) => s.id).sort());
});
