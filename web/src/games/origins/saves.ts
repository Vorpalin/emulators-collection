import type { SaveSlot } from './originsSession.ts';
import type { SpiritIntensity } from './spiritSettings.ts';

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

interface MemoryRecord {
  state: string | null;
  spiritIntensity: SpiritIntensity | null;
}

export function createMemorySaves(): SaveStorage {
  const records = new Map<number, MemoryRecord>();
  const record = (index: number): MemoryRecord => {
    const current = records.get(index) ?? { state: null, spiritIntensity: null };
    records.set(index, current);
    return current;
  };
  return {
    slot: (index) => ({
      read: async () => record(index).state,
      write: async (state) => {
        record(index).state = state;
      },
      readSpiritIntensity: async () => record(index).spiritIntensity,
      writeSpiritIntensity: async (value) => {
        record(index).spiritIntensity = value;
      },
    }),
    clear: async (index) => {
      records.delete(index);
    },
  };
}

const STORE = 'saves';

/** One record per user, game and slot. Progress and presentation settings share the same record. */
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

  async function readRecord(index: number): Promise<Record<string, unknown>> {
    return (
      ((await run('readonly', (store) => store.get(key(index)))) as
        Record<string, unknown> | undefined) ?? {}
    );
  }

  function updateRecord(index: number, patch: Record<string, unknown>): Promise<void> {
    return new Promise((resolve, reject) => {
      const transaction = database.transaction(STORE, 'readwrite');
      const store = transaction.objectStore(STORE);
      const request = store.get(key(index));
      request.onsuccess = () => {
        const current = (request.result as Record<string, unknown> | undefined) ?? {};
        store.put({ ...current, schemaVersion: 1, gameId, ...patch }, key(index));
      };
      transaction.oncomplete = () => resolve();
      transaction.onabort = () => reject(transaction.error);
      transaction.onerror = () => reject(transaction.error);
    });
  }

  return {
    slot: (index) => ({
      async read() {
        const record = await readRecord(index);
        return typeof record.state === 'string' ? record.state : null;
      },
      async write(state) {
        await updateRecord(index, { state });
      },
      async readSpiritIntensity() {
        const value = (await readRecord(index)).spiritIntensity;
        return value === 'discreet' || value === 'normal' || value === 'expressive' ? value : null;
      },
      async writeSpiritIntensity(value) {
        await updateRecord(
          index,
          value === null ? { spiritIntensity: null } : { spiritIntensity: value },
        );
      },
    }),
    async clear(index) {
      await run('readwrite', (store) => store.delete(key(index)));
    },
  };
}
