import assert from 'node:assert/strict';
import test from 'node:test';
import { DATABASE_VERSION, needsSaveStateIndex } from '../src/lib/emulatorDatabase.ts';

test('IndexedDB schema version advances to the additive migration', () => {
  assert.equal(DATABASE_VERSION, 5);
});

test('migration adds the save-state index only when it is missing', () => {
  assert.equal(needsSaveStateIndex([]), true);
  assert.equal(needsSaveStateIndex(['byGame']), false);
  assert.equal(needsSaveStateIndex(['legacyIndex']), true);
});
