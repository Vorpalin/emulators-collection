import assert from 'node:assert/strict';
import test from 'node:test';
import { decodeBackup, encodeBackup } from '../src/lib/libraryBackup.ts';

const entry = {
  game: {
    id: 'game-a',
    owner_id: 'guest',
    title: 'Demo',
    system: 'chip8',
    size_bytes: 3,
    created_at: '2026-01-01T00:00:00.000Z',
  },
  rom: new Blob([new Uint8Array([1, 2, 3])]),
  battery: new Uint8Array([4, 5]),
  saveStates: [
    {
      gameId: 'game-a',
      slotId: 's1',
      name: 'Slot 1',
      data: '{}',
      thumbnail: 'data:image/png;base64,AA==',
      createdAt: 1,
      updatedAt: 2,
    },
  ],
};

test('a backup round-trips ROMs, battery saves and save states', async () => {
  const [decoded] = await decodeBackup(encodeBackup([entry]));

  assert.deepEqual(decoded.game, entry.game);
  assert.deepEqual([...new Uint8Array(await decoded.rom.arrayBuffer())], [1, 2, 3]);
  assert.deepEqual([...decoded.battery], [4, 5]);
  assert.deepEqual(decoded.saveStates, entry.saveStates);
});

test('damaged or hostile backups are rejected', async () => {
  const valid = encodeBackup([entry]);
  const remote = { ...entry.saveStates[0], thumbnail: 'https://example.com/a.png' };
  const invalid = [
    new Blob(['not a backup']),
    valid.slice(0, valid.size - 1),
    new Blob([valid, 'x']),
    encodeBackup([entry, entry]),
    encodeBackup([{ ...entry, game: { ...entry.game, system: 'toString' } }]),
    encodeBackup([{ ...entry, saveStates: [remote] }]),
  ];

  for (const file of invalid) {
    await assert.rejects(decodeBackup(file), /valid PortalByte backup/);
  }
});
