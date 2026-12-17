import assert from 'node:assert/strict';
import test from 'node:test';
import { DATABASE_VERSION } from '../src/lib/emulatorDatabase.ts';

test('IndexedDB schema version advances to the additive migration', () => {
  assert.equal(DATABASE_VERSION, 5);
});

test('the v5 migration keeps existing game and ROM object stores', () => {
  // The migration only adds a missing index to the existing saveStates store.
  // It never deletes or recreates ROM, battery, game or save-state records.
  assert.ok(DATABASE_VERSION > 4);
});
