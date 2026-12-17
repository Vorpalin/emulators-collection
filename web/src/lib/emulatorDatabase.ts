/**
 * Shared IndexedDB database for browser-local emulator data.
 *
 * All user-owned game data stays in this browser. Supabase is used only to
 * bootstrap metadata for ROMs already present locally during the migration.
 */
const DATABASE_NAME = 'emulators-collection';
export const DATABASE_VERSION = 5;

export const ROM_STORE = 'roms';
export const BATTERY_STORE = 'battery';
export const GAME_STORE = 'games';
export const SAVE_STATE_STORE = 'saveStates';

let databasePromise: Promise<IDBDatabase> | undefined;

export function openEmulatorDatabase(): Promise<IDBDatabase> {
  if (typeof indexedDB === 'undefined') {
    return Promise.reject(new Error('IndexedDB is not available in this browser.'));
  }

  if (!databasePromise) {
    databasePromise = new Promise((resolve, reject) => {
      const request = indexedDB.open(DATABASE_NAME, DATABASE_VERSION);

      request.onupgradeneeded = () => {
        const database = request.result;

        if (!database.objectStoreNames.contains(ROM_STORE)) {
          database.createObjectStore(ROM_STORE);
        }
        if (!database.objectStoreNames.contains(BATTERY_STORE)) {
          database.createObjectStore(BATTERY_STORE, { keyPath: 'gameId' });
        }
        if (!database.objectStoreNames.contains(GAME_STORE)) {
          database.createObjectStore(GAME_STORE, { keyPath: 'id' });
        }
        if (!database.objectStoreNames.contains(SAVE_STATE_STORE)) {
          const states = database.createObjectStore(SAVE_STATE_STORE, {
            keyPath: ['gameId', 'slotId'],
          });
          states.createIndex('byGame', 'gameId', { unique: false });
        } else {
          // Repair databases created by older builds that have the store but
          // are missing its lookup index. Existing records are left untouched.
          const upgrade = request.transaction;
          if (upgrade) {
            const states = upgrade.objectStore(SAVE_STATE_STORE);
            if (!states.indexNames.contains('byGame')) {
              states.createIndex('byGame', 'gameId', { unique: false });
            }
          }
        }
      };

      request.onsuccess = () => {
        const database = request.result;
        database.onversionchange = () => {
          database.close();
          databasePromise = undefined;
        };
        resolve(database);
      };

      request.onerror = () => {
        databasePromise = undefined;
        reject(request.error ?? new Error('Unable to open emulator browser storage.'));
      };

      request.onblocked = () => {
        databasePromise = undefined;
        reject(
          new Error('IndexedDB upgrade is blocked by another tab. Close other app tabs and retry.'),
        );
      };
    });
  }

  return databasePromise;
}
