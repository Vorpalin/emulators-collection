import type { SystemId } from '../emulator/systems';
import type { Game } from '../types';

export type LibrarySortMode = 'recent' | 'oldest' | 'az' | 'za';

/** Filters and sorts a library without mutating the caller's game array. */
export function filterAndSortGames<T extends Pick<Game, 'title' | 'system' | 'created_at'>>(
  games: readonly T[],
  filter: SystemId | 'all',
  query: string,
  sort: LibrarySortMode,
): T[] {
  const normalizedQuery = query.trim().toLocaleLowerCase();
  return games
    .filter(
      (game) =>
        (filter === 'all' || game.system === filter) &&
        game.title.toLocaleLowerCase().includes(normalizedQuery),
    )
    .sort((a, b) => {
      if (sort === 'az') return a.title.localeCompare(b.title);
      if (sort === 'za') return b.title.localeCompare(a.title);
      const dateA = new Date(a.created_at).getTime();
      const dateB = new Date(b.created_at).getTime();
      return sort === 'oldest' ? dateA - dateB : dateB - dateA;
    });
}
