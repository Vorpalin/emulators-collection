import { useEffect, useState } from 'react';
import { loadLocalGame, loadRom } from '../useGames';
import type { Game } from '../../types';

export type PlayerStatus = 'loading' | 'ready' | 'playing' | 'error';

/** Loads a game and its ROM from the browser library. */
export function useGameLoader(gameId: string | undefined) {
  const [game, setGame] = useState<Game | null>(null);
  const [rom, setRom] = useState<Uint8Array | null>(null);
  const [status, setStatus] = useState<PlayerStatus>('loading');
  const [error, setError] = useState<string | null>(null);

  useEffect(() => {
    let cancelled = false;
    setError(null);
    setGame(null);
    setRom(null);
    setStatus('loading');

    (async () => {
      try {
        if (!gameId) throw new Error('Missing game identifier.');

        const g = await loadLocalGame(gameId);
        if (!g) {
          throw new Error(
            'This game is not part of this browser library. Import its ROM in this browser to play it.',
          );
        }

        const bytes = await loadRom(g);

        if (cancelled) return;

        setGame(g);
        setRom(bytes);
        setStatus('ready');
      } catch (e) {
        if (cancelled) return;

        setError(e instanceof Error ? e.message : String(e));
        setStatus('error');
      }
    })();

    return () => {
      cancelled = true;
    };
  }, [gameId]);

  return { game, rom, status, setStatus, error, setError };
}
