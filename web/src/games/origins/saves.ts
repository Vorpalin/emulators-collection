import type { SaveSlot } from './originsSession.ts';

export const SLOT_COUNT = 3;

export interface SaveStorage {
  slot(index: number): SaveSlot;
  clear(index: number): Promise<void>;
}

export interface SlotSummary {
  found: number;
  completed: boolean;
}

/** What the title screen shows. An unreadable save counts as an empty progression. */
export function summarize(state: string): SlotSummary {
  try {
    const { found, completed } = JSON.parse(state) as { found?: unknown; completed?: unknown };
    return { found: Array.isArray(found) ? found.length : 0, completed: completed === true };
  } catch {
    return { found: 0, completed: false };
  }
}

export function createMemorySaves(): SaveStorage {
  const states = new Map<number, string>();
  return {
    slot: (index) => ({
      read: async () => states.get(index) ?? null,
      write: async (state) => {
        states.set(index, state);
      },
    }),
    clear: async (index) => {
      states.delete(index);
    },
  };
}

const STORE = 'saves';

/** One record per user, game and slot. A transaction replaces a save atomically. */
export async function openIndexedDbSaves(
  factory: IDBFactory,
  userId = 'guest',
  gameId = 'origins',
): Promise<SaveStorage> {
  const database = await new Promise<IDBDatabase>((resolve, reject) => {
    const request = factory.open('portalbyte-games', 1);
    request.onupgradeneeded = () => request.result.createObjectStore(STORE);
    request.onsuccess = () => resolve(request.result);
    request.onerror = () => reject(request.error);
  });

  function run<T>(mode: IDBTransactionMode, action: (store: IDBObjectStore) => IDBRequest<T>) {
    return new Promise<T>((resolve, reject) => {
      const transaction = database.transaction(STORE, mode);
      const request = action(transaction.objectStore(STORE));
      transaction.oncomplete = () => resolve(request.result);
      transaction.onabort = () => reject(transaction.error);
    });
  }

  const key = (index: number) => [userId, gameId, index];

  return {
    slot: (index) => ({
      async read() {
        const record = await run('readonly', (store) => store.get(key(index)));
        return (record as { state?: string } | undefined)?.state ?? null;
      },
      async write(state) {
        const record = { schemaVersion: 1, gameId, state };
        await run('readwrite', (store) => store.put(record, key(index)));
      },
    }),
    async clear(index) {
      await run('readwrite', (store) => store.delete(key(index)));
    },
  };
}
