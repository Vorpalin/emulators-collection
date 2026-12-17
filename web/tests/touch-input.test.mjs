import assert from 'node:assert/strict';
import test from 'node:test';
import { transitionPressedActions } from '../src/emulator/touchInput.ts';

test('independent controls can be held at the same time', () => {
  const up = transitionPressedActions(new Set(), 'UP', true);
  assert.ok(up);
  const upAndA = transitionPressedActions(up, 'A', true);
  assert.ok(upAndA);
  assert.deepEqual([...upAndA].sort(), ['A', 'UP']);
});

test('releasing one control keeps other simultaneous controls held', () => {
  const current = new Set(['UP', 'A', 'B']);
  const next = transitionPressedActions(current, 'A', false);
  assert.ok(next);
  assert.deepEqual([...next].sort(), ['B', 'UP']);
  assert.deepEqual([...current].sort(), ['A', 'B', 'UP']);
});

test('duplicate pointer press and release events are ignored', () => {
  const pressed = transitionPressedActions(new Set(['A']), 'A', true);
  assert.equal(pressed, null);
  const released = transitionPressedActions(new Set(), 'A', false);
  assert.equal(released, null);
});

test('releasing the final held action leaves an empty state', () => {
  const next = transitionPressedActions(new Set(['START']), 'START', false);
  assert.ok(next);
  assert.equal(next.size, 0);
});
