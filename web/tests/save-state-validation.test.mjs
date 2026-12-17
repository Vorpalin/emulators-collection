import assert from 'node:assert/strict';
import test from 'node:test';
import { validateSaveStatePayload } from '../src/lib/saveStateValidation.ts';
import { saveStateKey } from '../src/lib/saveStateKey.ts';

test('accepts a complete save-state record', () => {
  assert.equal(
    validateSaveStatePayload({
      gameId: 'game-a',
      slotId: 'slot-1',
      name: 'Before boss',
      data: '{"state":1}',
      createdAt: 1,
      updatedAt: 2,
    }),
    true,
  );
});

test('rejects records without game or slot identity', () => {
  assert.equal(
    validateSaveStatePayload({
      gameId: '',
      slotId: 'slot-1',
      name: 'Save',
      data: '{}',
      createdAt: 1,
      updatedAt: 2,
    }),
    false,
  );
  assert.equal(
    validateSaveStatePayload({
      gameId: 'game-a',
      slotId: ' ',
      name: 'Save',
      data: '{}',
      createdAt: 1,
      updatedAt: 2,
    }),
    false,
  );
});

test('rejects missing or corrupted payload fields', () => {
  assert.equal(
    validateSaveStatePayload({
      gameId: 'game-a',
      slotId: 'slot-1',
      name: '',
      data: '{}',
      createdAt: 1,
      updatedAt: 2,
    }),
    false,
  );
  assert.equal(
    validateSaveStatePayload({
      gameId: 'game-a',
      slotId: 'slot-1',
      name: 'Save',
      data: null,
      createdAt: 1,
      updatedAt: 2,
    }),
    false,
  );
  assert.equal(validateSaveStatePayload(null), false);
});

test('compound keys isolate identical slot IDs across games', () => {
  assert.notDeepEqual(saveStateKey('game-a', 'slot-1'), saveStateKey('game-b', 'slot-1'));
  assert.deepEqual(saveStateKey('game-a', 'slot-1'), ['game-a', 'slot-1']);
});
