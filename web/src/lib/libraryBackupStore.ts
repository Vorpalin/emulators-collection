import {
  BATTERY_STORE,
  GAME_STORE,
  ROM_STORE,
  SAVE_STATE_STORE,
  openEmulatorDatabase,
} from './emulatorDatabase';
import { decodeBackup, encodeBackup, type BackupEntry } from './libraryBackup';
import { validateSaveStatePayload, type SaveStatePayload } from './saveStateValidation';
import type { Game } from '../types';

const STORES = [GAME_STORE, ROM_STORE, BATTERY_STORE, SAVE_STATE_STORE];

function done(transaction: IDBTransaction): Promise<void> {
  return new Promise((resolve, reject) => {
    const fail = () => reject(transaction.error ?? new Error('Library backup transaction failed.'));
    transaction.oncomplete = () => resolve();
    transaction.onerror = fail;
    transaction.onabort = fail;
  });
}

/** Builds one file holding every game, ROM, in-game save and save state. */
export async function exportLibrary(): Promise<Blob> {
  const database = await openEmulatorDatabase();
  // One transaction, so the backup is a consistent snapshot.
  const transaction = database.transaction(STORES, 'readonly');
  const games = transaction.objectStore(GAME_STORE).getAll();
  const romKeys = transaction.objectStore(ROM_STORE).getAllKeys();
  const roms = transaction.objectStore(ROM_STORE).getAll();
  const batteries = transaction.objectStore(BATTERY_STORE).getAll();
  const states = transaction.objectStore(SAVE_STATE_STORE).getAll();
  await done(transaction);

  const romById = new Map(romKeys.result.map((key, i) => [String(key), roms.result[i] as Blob]));
  const batteryById = new Map(
    (batteries.result as { gameId: string; data: Uint8Array }[]).map((r) => [r.gameId, r.data]),
  );
  const validStates = (states.result as SaveStatePayload[]).filter(validateSaveStatePayload);

  // A game without its ROM cannot be played, so it is left out.
  const entries: BackupEntry[] = (games.result as Game[]).flatMap((game) => {
    const rom = romById.get(game.id);
    if (!rom) return [];
    return [
      {
        game,
        rom,
        battery: batteryById.get(game.id) ?? null,
        saveStates: validStates.filter((state) => state.gameId === game.id),
      },
    ];
  });
  return encodeBackup(entries);
}

/**
 * Restores a backup. Games already in the library are left untouched, so importing never
 * overwrites newer progress. Everything is written in a single transaction.
 */
export async function importLibrary(
  file: Blob,
  ownerId: string,
): Promise<{ imported: number; skipped: number }> {
  const entries = await decodeBackup(file);
  const database = await openEmulatorDatabase();
  const transaction = database.transaction(STORES, 'readwrite');
  const completed = done(transaction);
  const existingKeys = transaction.objectStore(GAME_STORE).getAllKeys();
  let imported = 0;

  existingKeys.onsuccess = () => {
    const existing = new Set(existingKeys.result.map(String));
    for (const { game, rom, battery, saveStates } of entries) {
      if (existing.has(game.id)) continue;
      transaction.objectStore(GAME_STORE).put({ ...game, owner_id: ownerId });
      transaction.objectStore(ROM_STORE).put(rom, game.id);
      if (battery) {
        transaction
          .objectStore(BATTERY_STORE)
          .put({ gameId: game.id, data: battery, updatedAt: Date.now() });
      }
      for (const state of saveStates) transaction.objectStore(SAVE_STATE_STORE).put(state);
      imported++;
    }
  };

  await completed;
  return { imported, skipped: entries.length - imported };
}
