import { useCallback, useEffect, useState } from 'react';
import { useAuth } from '../auth/AuthProvider';
import { GUEST_MODE, GUEST_USER_ID } from '../lib/config';
import { deleteRom, getRom, listRomIds, saveRom } from '../lib/romStore';
import { deleteBattery } from '../lib/batteryStore';
import { deleteGame, getGame, listGames, saveGame } from '../lib/gameStore';
import { LocalizedError } from '../lib/errors';
import { validateRomFile } from '../lib/romValidation';
import { normalizeGameTitle } from '../lib/gameMetadata';
import type { SystemId } from '../emulator/systems';
import type { Game } from '../types';

export interface NewGame {
  title: string;
  system: SystemId;
  file: File;
}

/** Manages game metadata, ROM binaries and battery saves locally in this browser. */
export function useGames() {
  const { user } = useAuth();
  const [games, setGames] = useState<Game[]>([]);
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState<string | null>(null);

  const refresh = useCallback(async () => {
    setLoading(true);
    try {
      setGames(await listGames());
      setError(null);
    } catch (cause) {
      setError(cause instanceof Error ? cause.message : String(cause));
    } finally {
      setLoading(false);
    }
  }, []);

  useEffect(() => {
    void refresh();
  }, [refresh]);

  const add = useCallback(async ({ title, system, file }: NewGame): Promise<void> => {
    const normalizedTitle = normalizeGameTitle(title);
    const fileError = validateRomFile(file, system);
    if (fileError) throw new Error(fileError);

    const ownerId = GUEST_MODE ? GUEST_USER_ID : user?.id;
    if (!ownerId) {
      throw new LocalizedError('sessionExpired', 'Your session has expired. Sign in again.');
    }

    const game: Game = {
      id: crypto.randomUUID(),
      owner_id: ownerId,
      title: normalizedTitle,
      system,
      size_bytes: file.size,
      created_at: new Date().toISOString(),
    };

    await saveRom(game.id, file);
    try {
      await saveGame(game);
    } catch (cause) {
      await deleteRom(game.id).catch(() => undefined);
      throw cause;
    }

    setGames((previous) => [game, ...previous]);
  }, [user]);

  const rename = useCallback(async (game: Game, title: string): Promise<void> => {
    const normalizedTitle = title.trim();
    if (!normalizedTitle) throw new Error('A game title cannot be empty.');
    const updatedGame = { ...game, title: normalizedTitle };
    await saveGame(updatedGame);
    setGames((previous) => previous.map((entry) => (entry.id === game.id ? updatedGame : entry)));
  }, []);

  const remove = useCallback(async (game: Game): Promise<void> => {
    await deleteRom(game.id);
    await deleteBattery(game.id).catch((storageError) => {
      console.warn('Could not delete the local battery save:', storageError);
    });
    await deleteGame(game.id);
    setGames((previous) => previous.filter((entry) => entry.id !== game.id));
  }, []);

  return { games, loading, error, add, rename, remove, refresh };
}

export async function loadRom(game: Game): Promise<Uint8Array> {
  return getRom(game.id);
}

export function loadLocalGame(gameId: string): Promise<Game | undefined> {
  return getGame(gameId);
}

/** Lists the local ROM identifiers, useful to storage diagnostics. */
export async function getLocalRomCount(): Promise<number> {
  return (await listRomIds()).length;
}
