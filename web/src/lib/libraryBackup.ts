/**
 * Single-file backup of the browser library.
 *
 * Layout: magic, manifest length (uint32, little endian), JSON manifest, then every ROM
 * followed by its battery save, in manifest order. Binary data is not base64-encoded.
 */
import { LocalizedError } from './errors.ts';
import { normalizeGameTitle } from './gameMetadata.ts';
import { validateSaveStatePayload, type SaveStatePayload } from './saveStateValidation.ts';
import { SYSTEMS } from '../emulator/systems.ts';
import type { Game } from '../types';

export interface BackupEntry {
  game: Game;
  rom: Blob;
  battery: Uint8Array | null;
  saveStates: SaveStatePayload[];
}

interface ManifestEntry {
  game: Game;
  romSize: number;
  /** -1 when the game has no battery save. */
  batterySize: number;
  saveStates: SaveStatePayload[];
}

const MAGIC = 'PBLIB001';
const HEADER_SIZE = MAGIC.length + 4;
const MAX_MANIFEST_SIZE = 64 * 1024 * 1024;

function invalid(cause?: unknown): LocalizedError {
  return new LocalizedError('backupInvalid', 'This file is not a valid PortalByte backup.', {
    cause,
  });
}

export function encodeBackup(entries: readonly BackupEntry[]): Blob {
  const games: ManifestEntry[] = entries.map(({ game, rom, battery, saveStates }) => ({
    game,
    romSize: rom.size,
    batterySize: battery ? battery.byteLength : -1,
    saveStates,
  }));
  const manifest = new TextEncoder().encode(JSON.stringify({ games }));
  const length = new Uint8Array(4);
  new DataView(length.buffer).setUint32(0, manifest.byteLength, true);

  const parts: BlobPart[] = [MAGIC, length, manifest];
  for (const { rom, battery } of entries) {
    parts.push(rom);
    if (battery) parts.push(new Uint8Array(battery));
  }
  return new Blob(parts, { type: 'application/octet-stream' });
}

function isSize(value: unknown, minimum: number): value is number {
  return Number.isSafeInteger(value) && (value as number) >= minimum;
}

function parseGame(value: unknown): Game {
  const game = value as Game;
  if (
    !game ||
    typeof game.id !== 'string' ||
    !game.id.trim() ||
    typeof game.title !== 'string' ||
    typeof game.created_at !== 'string' ||
    !Object.hasOwn(SYSTEMS, game.system)
  ) {
    throw invalid();
  }
  return {
    id: game.id,
    owner_id: String(game.owner_id),
    title: normalizeGameTitle(game.title.slice(0, 80)),
    system: game.system,
    size_bytes: null,
    created_at: game.created_at,
  };
}

/** Reads and fully validates a backup, so that nothing is written from a damaged file. */
export async function decodeBackup(file: Blob): Promise<BackupEntry[]> {
  try {
    const header = new Uint8Array(await file.slice(0, HEADER_SIZE).arrayBuffer());
    if (
      header.byteLength !== HEADER_SIZE ||
      new TextDecoder().decode(header.subarray(0, MAGIC.length)) !== MAGIC
    ) {
      throw invalid();
    }
    const manifestSize = new DataView(header.buffer).getUint32(MAGIC.length, true);
    if (manifestSize > MAX_MANIFEST_SIZE) throw invalid();

    let offset = HEADER_SIZE + manifestSize;
    const manifest = JSON.parse(await file.slice(HEADER_SIZE, offset).text()) as {
      games: ManifestEntry[];
    };
    const ids = new Set<string>();
    const entries: BackupEntry[] = [];

    for (const item of manifest.games) {
      const game = parseGame(item.game);
      if (
        ids.has(game.id) ||
        !isSize(item.romSize, 1) ||
        !isSize(item.batterySize, -1) ||
        !Array.isArray(item.saveStates) ||
        !item.saveStates.every(
          (state) => validateSaveStatePayload(state) && state.gameId === game.id,
        )
      ) {
        throw invalid();
      }
      ids.add(game.id);

      const rom = file.slice(offset, (offset += item.romSize));
      let battery: Uint8Array | null = null;
      if (item.batterySize >= 0) {
        const bytes = file.slice(offset, (offset += item.batterySize));
        battery = new Uint8Array(await bytes.arrayBuffer());
      }
      entries.push({
        game: { ...game, size_bytes: rom.size },
        rom,
        battery,
        saveStates: item.saveStates,
      });
    }

    // A truncated or padded file does not match the sizes announced by its manifest.
    if (offset !== file.size) throw invalid();
    return entries;
  } catch (error) {
    throw error instanceof LocalizedError ? error : invalid(error);
  }
}
