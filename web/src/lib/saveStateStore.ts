import { SAVE_STATE_STORE, openEmulatorDatabase } from './emulatorDatabase.ts';
import { validateSaveStatePayload } from './saveStateValidation.ts';
import { saveStateKey } from './saveStateKey.ts';

export interface SaveStateRecord {
  gameId: string;
  slotId: string;
  name: string;
  data: string;
  /** Small image of the frame, as a data URL. Absent on saves made by older versions. */
  thumbnail?: string;
  createdAt: number;
  updatedAt: number;
}

async function withSaveStateStore<T>(
  mode: IDBTransactionMode,
  run: (store: IDBObjectStore) => IDBRequest<T>,
): Promise<T> {
  const database = await openEmulatorDatabase();

  return new Promise<T>((resolve, reject) => {
    let result: T;
    try {
      const transaction = database.transaction(SAVE_STATE_STORE, mode);
      const request = run(transaction.objectStore(SAVE_STATE_STORE));
      request.onsuccess = () => {
        result = request.result;
      };
      transaction.oncomplete = () => resolve(result);
      transaction.onerror = () =>
        reject(transaction.error ?? new Error('Save-state storage transaction failed.'));
      transaction.onabort = () =>
        reject(transaction.error ?? new Error('Save-state storage transaction aborted.'));
    } catch (error) {
      reject(error);
    }
  });
}

/** Lists the local save-state slots belonging to one game, newest first. */
export async function listSaveStates(gameId: string): Promise<SaveStateRecord[]> {
  if (!gameId.trim()) throw new Error('A game identifier is required.');
  const records = await withSaveStateStore<SaveStateRecord[]>('readonly', (store) =>
    store.index('byGame').getAll(gameId),
  );
  if (!Array.isArray(records) || !records.every(validateSaveStatePayload)) {
    throw new Error(
      'One or more save-state records are corrupted. Delete the affected slot and save again.',
    );
  }
  return records.sort((a, b) => b.updatedAt - a.updatedAt);
}

/** Loads one named local save-state slot. */
export function getSaveState(gameId: string, slotId: string): Promise<SaveStateRecord | undefined> {
  if (!gameId.trim() || !slotId.trim()) {
    throw new Error('A game identifier and slot identifier are required.');
  }
  return withSaveStateStore<SaveStateRecord | undefined>('readonly', (store) =>
    store.get(saveStateKey(gameId, slotId)),
  ).then((record) => {
    if (record !== undefined && !validateSaveStatePayload(record)) {
      throw new Error('This save state is corrupted and cannot be loaded.');
    }
    return record;
  });
}

/** Creates or replaces a local save-state slot without affecting battery RAM. */
export async function putSaveState(
  gameId: string,
  slotId: string,
  name: string,
  data: string,
  thumbnail?: string | null,
): Promise<void> {
  if (!gameId.trim() || !slotId.trim()) {
    throw new Error('A game identifier and slot identifier are required.');
  }
  if (!name.trim() || !data.trim()) {
    throw new Error('A save-state name and payload are required.');
  }

  const previous = await getSaveState(gameId, slotId);
  const now = Date.now();
  const record: SaveStateRecord = {
    gameId,
    slotId,
    name: name.trim().slice(0, 80),
    data,
    ...(thumbnail ? { thumbnail } : {}),
    createdAt: previous?.createdAt ?? now,
    updatedAt: now,
  };
  await withSaveStateStore('readwrite', (store) => store.put(record));
}

/** Deletes a local save-state slot. */
export async function deleteSaveState(gameId: string, slotId: string): Promise<void> {
  if (!gameId.trim() || !slotId.trim()) {
    throw new Error('A game identifier and slot identifier are required.');
  }
  await withSaveStateStore('readwrite', (store) => store.delete(saveStateKey(gameId, slotId)));
}

/** Deletes every save-state slot of one game. */
export async function deleteSaveStatesForGame(gameId: string): Promise<void> {
  // Keys are [gameId, slotId]; an empty array sorts after every string.
  await withSaveStateStore('readwrite', (store) =>
    store.delete(IDBKeyRange.bound([gameId], [gameId, []])),
  );
}
