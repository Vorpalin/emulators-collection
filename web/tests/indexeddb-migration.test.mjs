import assert from 'node:assert/strict';
import test from 'node:test';
import {
  DATABASE_VERSION,
  needsSaveStateIndex,
  openEmulatorDatabase,
} from '../src/lib/emulatorDatabase.ts';

function openAtVersion(version) {
  return new Promise((resolve, reject) => {
    const request = indexedDB.open('emulators-collection', version);
    request.onupgradeneeded = () => {
      const database = request.result;
      database.createObjectStore('roms');
      database.createObjectStore('battery', { keyPath: 'gameId' });
      database.createObjectStore('games', { keyPath: 'id' });
      database.createObjectStore('saveStates', { keyPath: ['gameId', 'slotId'] });
    };
    request.onerror = () => reject(request.error);
    request.onsuccess = () => resolve(request.result);
  });
}

function requestResult(request) {
  return new Promise((resolve, reject) => {
    request.onsuccess = () => resolve(request.result);
    request.onerror = () => reject(request.error);
  });
}

test('IndexedDB schema version advances to the additive migration', () => {
  assert.equal(DATABASE_VERSION, 5);
});

test('migration adds the save-state index only when it is missing', () => {
  assert.equal(needsSaveStateIndex([]), true);
  assert.equal(needsSaveStateIndex(['byGame']), false);
  assert.equal(needsSaveStateIndex(['legacyIndex']), true);
});

test(
  'upgrading a v4 library preserves records and adds the missing index',
  { skip: !globalThis.indexedDB },
  async () => {
    await new Promise((resolve, reject) => {
      const request = indexedDB.deleteDatabase('emulators-collection');
      request.onsuccess = resolve;
      request.onerror = () => reject(request.error);
    });

    const legacy = await openAtVersion(4);
    const transaction = legacy.transaction(
      ['roms', 'battery', 'games', 'saveStates'],
      'readwrite',
    );
    transaction.objectStore('roms').put(new Blob(['rom-data']), 'game-a');
    transaction.objectStore('battery').put({ gameId: 'game-a', data: [1, 2, 3] });
    transaction.objectStore('games').put({ id: 'game-a', title: 'Legacy game' });
    transaction.objectStore('saveStates').put({
      gameId: 'game-a',
      slotId: 'slot-1',
      name: 'Legacy save',
      data: '{"state":1}',
      createdAt: 1,
      updatedAt: 1,
    });
    await new Promise((resolve, reject) => {
      transaction.oncomplete = resolve;
      transaction.onerror = () => reject(transaction.error);
      transaction.onabort = () => reject(transaction.error);
    });
    legacy.close();

    const upgraded = await openEmulatorDatabase();
    assert.equal(upgraded.version, 5);
    const read = upgraded.transaction(['roms', 'games', 'saveStates'], 'readonly');
    const hasSaveStateIndex = read.objectStore('saveStates').indexNames.contains('byGame');
    const gameRequest = requestResult(read.objectStore('games').get('game-a'));
    const romRequest = requestResult(read.objectStore('roms').get('game-a'));
    const [game, rom] = await Promise.all([gameRequest, romRequest]);
    assert.equal(game.title, 'Legacy game');
    assert.equal(rom.size, 8);
    assert.equal(hasSaveStateIndex, true);
    upgraded.close();
  },
);
