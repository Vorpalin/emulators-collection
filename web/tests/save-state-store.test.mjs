import assert from 'node:assert/strict';
import test from 'node:test';
import {
  deleteSaveState,
  getSaveState,
  listSaveStates,
  putSaveState,
} from '../src/lib/saveStateStore.ts';

test(
  'save-state CRUD is scoped to a game and slot',
  { skip: !globalThis.indexedDB },
  async () => {
    await new Promise((resolve, reject) => {
      const request = indexedDB.deleteDatabase('emulators-collection');
      request.onsuccess = resolve;
      request.onerror = () => reject(request.error);
    });

    await putSaveState('game-a', 'slot-1', 'Before boss', '{"state":"a"}');
    await putSaveState('game-b', 'slot-1', 'Different game', '{"state":"b"}');

    assert.equal((await getSaveState('game-a', 'slot-1'))?.data, '{"state":"a"}');
    assert.equal((await getSaveState('game-b', 'slot-1'))?.data, '{"state":"b"}');
    assert.deepEqual(
      (await listSaveStates('game-a')).map((slot) => slot.slotId),
      ['slot-1'],
    );

    await deleteSaveState('game-a', 'slot-1');
    assert.equal(await getSaveState('game-a', 'slot-1'), undefined);
    assert.equal((await getSaveState('game-b', 'slot-1'))?.data, '{"state":"b"}');
  },
);
