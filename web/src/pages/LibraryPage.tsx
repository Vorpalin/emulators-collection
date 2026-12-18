import { useEffect, useMemo, useRef, useState, type FormEvent } from 'react';
import { AlertCircle, Plus, Search, Sparkles, X, SlidersHorizontal } from 'lucide-react';
import AddGameForm from '../components/AddGameForm';
import GameCard from '../components/GameCard';
import { useGames } from '../hooks/useGames';
import { ACCEPTED_EXTENSIONS, SYSTEM_LIST, type SystemId } from '../emulator/systems';
import type { Game } from '../types';
import { filterAndSortGames, type LibrarySortMode } from '../lib/gameLibrary';
import { useI18n } from '../i18n/I18nProvider';
import { toErrorMessage } from '../lib/errorMessage';
import RetroGhostMascot from '../components/RetroGhostMascot';

export default function LibraryPage() {
  const { games, loading, error, add, rename, remove } = useGames();
  const { t } = useI18n();
  const [filter, setFilter] = useState<SystemId | 'all'>('all');
  const [query, setQuery] = useState('');
  const [sort, setSort] = useState<LibrarySortMode>('recent');
  const [adding, setAdding] = useState(false);
  const [actionError, setActionError] = useState<string | null>(null);
  const [deletingGameId, setDeletingGameId] = useState<string | null>(null);
  const [deleteMessage, setDeleteMessage] = useState<string | null>(null);
  const [dialogAction, setDialogAction] = useState<{
    kind: 'rename' | 'delete';
    game: Game;
  } | null>(null);
  const [renameTitle, setRenameTitle] = useState('');
  const dialogRef = useRef<HTMLDialogElement>(null);
  const renameInputRef = useRef<HTMLInputElement>(null);

  useEffect(() => {
    const dialog = dialogRef.current;
    if (!dialog) return;
    if (dialogAction && !dialog.open) {
      dialog.showModal();
      if (dialogAction.kind === 'rename') renameInputRef.current?.focus();
    } else if (!dialogAction && dialog.open) {
      dialog.close();
    }
  }, [dialogAction]);

  const filtered = useMemo(
    () => filterAndSortGames(games, filter, query, sort),
    [games, filter, query, sort],
  );

  const onRename = (game: Game) => {
    setRenameTitle(game.title);
    setDialogAction({ kind: 'rename', game });
  };

  const onDelete = (game: Game) => {
    if (deletingGameId) return;
    setDialogAction({ kind: 'delete', game });
  };

  const closeDialog = () => setDialogAction(null);

  const submitDialogAction = (event: FormEvent<HTMLFormElement>) => {
    event.preventDefault();
    if (!dialogAction) return;

    const { kind, game } = dialogAction;
    closeDialog();
    setActionError(null);
    setDeleteMessage(null);

    if (kind === 'rename') {
      const nextTitle = renameTitle.trim();
      if (!nextTitle || nextTitle === game.title) return;
      rename(game, nextTitle).catch((err) =>
        setActionError(toErrorMessage(err, 'The library action could not be completed.')),
      );
      return;
    }

    setDeletingGameId(game.id);
    remove(game)
      .then(() => setDeleteMessage(t('gameRemoved', { title: game.title })))
      .catch((err) =>
        setActionError(toErrorMessage(err, 'The library action could not be completed.')),
      )
      .finally(() => setDeletingGameId(null));
  };

  const countForSystem = (systemId: SystemId | 'all') =>
    systemId === 'all' ? games.length : games.filter((game) => game.system === systemId).length;

  const pill = (active: boolean) =>
    `inline-flex min-h-10 items-center gap-2 rounded-xl border px-3.5 py-2 text-sm font-semibold whitespace-nowrap transition-colors focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-amber-400 focus-visible:ring-offset-2 focus-visible:ring-offset-slate-950 ${
      active
        ? 'border-amber-300 bg-amber-400 text-slate-950 shadow-md shadow-amber-950/30'
        : 'border-slate-600 bg-slate-800 text-slate-100 hover:border-slate-400 hover:bg-slate-700'
    }`;

  return (
    <div className="space-y-8">
      <section className="arcade-hero relative isolate overflow-hidden rounded-3xl border border-amber-400/15 bg-[var(--brand-midnight)] p-6 shadow-2xl shadow-black/10 sm:p-8 lg:p-10">
        <div className="pointer-events-none absolute -right-16 -top-24 h-72 w-72 rounded-full bg-amber-500/15 blur-3xl" />
        <div className="pointer-events-none absolute -bottom-24 right-1/4 h-56 w-56 rounded-full bg-teal-500/15 blur-3xl" />
        <div className="relative flex flex-col justify-between gap-6 md:flex-row md:items-center">
          <div className="max-w-2xl">
            <div className="mb-4 inline-flex items-center gap-2 rounded-full border border-amber-400/25 bg-amber-400/10 px-3 py-1.5 text-[11px] font-bold uppercase tracking-[0.18em] text-amber-300">
              <Sparkles className="h-3.5 w-3.5" /> {t('Collection')}
            </div>
            <h1 className="text-3xl font-bold tracking-tight text-[#E9E0CC] sm:text-4xl lg:text-5xl">
              {t('gameLibrary')}
            </h1>
            <p className="mt-3 max-w-xl text-sm leading-6 text-slate-300 sm:text-base">
              {t('libraryDescription')}
            </p>
            <div className="mt-6 flex flex-wrap gap-2 text-xs text-slate-300">
              <span className="rounded-lg border border-white/10 bg-white/5 px-3 py-2">
                {loading ? '…' : games.length} {games.length === 1 ? t('game') : t('games')}
              </span>
              <span className="rounded-lg border border-slate-800 bg-slate-950/60 px-3 py-1.5">
                {SYSTEM_LIST.length} {t('systemsSupported')}
              </span>
            </div>
          </div>
          <button
            type="button"
            onClick={() => setAdding((value) => !value)}
            aria-expanded={adding}
            aria-controls="add-game-form"
            className="inline-flex min-h-12 shrink-0 items-center justify-center gap-2 rounded-xl bg-amber-400 px-5 py-3 text-sm font-bold text-slate-950 shadow-lg shadow-amber-500/15 transition motion-safe:hover:-translate-y-0.5 hover:bg-amber-300 focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-amber-200"
          >
            <Plus className="h-4 w-4" /> {adding ? t('closeUpload') : t('addGame')}
          </button>
        </div>
      </section>

      {adding && <AddGameForm onSubmit={add} onCancel={() => setAdding(false)} />}

      <dialog
        ref={dialogRef}
        aria-labelledby="library-action-title"
        onCancel={(event) => {
          event.preventDefault();
          closeDialog();
        }}
        className="w-[min(100%-2rem,28rem)] rounded-2xl border border-slate-700 bg-slate-900 p-6 text-slate-100 shadow-2xl backdrop:bg-slate-950/70"
      >
        {dialogAction && (
          <form onSubmit={submitDialogAction} className="space-y-5">
            <div>
              <h2 id="library-action-title" className="text-lg font-semibold text-white">
                {dialogAction.kind === 'rename'
                  ? t('renameGame')
                  : t('deleteGame', { title: dialogAction.game.title })}
              </h2>
              {dialogAction.kind === 'rename' ? (
                <>
                  <label htmlFor="rename-game-title" className="mt-4 block text-sm text-slate-300">
                    {t('renameGamePrompt')}
                  </label>
                  <input
                    ref={renameInputRef}
                    aria-label={t('renameGamePrompt')}
                    id="rename-game-title"
                    value={renameTitle}
                    onChange={(event) => setRenameTitle(event.target.value)}
                    required
                    maxLength={120}
                    className="mt-2 w-full rounded-lg border border-slate-700 bg-slate-950 px-3 py-2 text-sm text-white outline-none focus-visible:ring-2 focus-visible:ring-amber-400"
                  />
                </>
              ) : (
                <p className="mt-3 text-sm text-slate-300">
                  {t('deleteConfirm', { title: dialogAction.game.title })}
                </p>
              )}
            </div>
            <div className="flex justify-end gap-3">
              <button
                type="button"
                onClick={closeDialog}
                className="rounded-lg border border-slate-700 px-4 py-2 text-sm text-slate-200 hover:bg-slate-800 focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-amber-400"
              >
                {t('cancel')}
              </button>
              <button
                type="submit"
                disabled={dialogAction.kind === 'delete' && deletingGameId !== null}
                className={`rounded-lg px-4 py-2 text-sm font-semibold focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-amber-400 ${
                  dialogAction.kind === 'delete'
                    ? 'bg-rose-500 text-white hover:bg-rose-400'
                    : 'bg-amber-400 text-slate-950 hover:bg-amber-300'
                }`}
              >
                {dialogAction.kind === 'delete'
                  ? t('deleteGame', { title: dialogAction.game.title })
                  : t('renameGame')}
              </button>
            </div>
          </form>
        )}
      </dialog>

      {(error || actionError) && (
        <div
          role="alert"
          className="flex items-center gap-3 rounded-xl border border-rose-500/30 bg-rose-500/10 px-4 py-3 text-sm text-rose-300"
        >
          <AlertCircle className="h-4 w-4 shrink-0" />
          <span>{actionError ?? error}</span>
          {actionError && (
            <button
              type="button"
              aria-label={t('dismiss')}
              className="ml-auto text-rose-200 underline"
              onClick={() => setActionError(null)}
            >
              {t('dismiss')}
            </button>
          )}
        </div>
      )}

      <section className="space-y-4">
        <div className="flex flex-col gap-4 xl:flex-row xl:items-center xl:justify-between">
          <div>
            <h2 className="text-lg font-semibold text-white">{t('browseGames')}</h2>
            <p className="mt-1 text-sm text-slate-400" role="status" aria-live="polite">
              {loading
                ? t('loadingCollection')
                : deletingGameId
                  ? t('removingGame')
                  : (deleteMessage ??
                    t('showingGames', { shown: filtered.length, total: games.length }))}
            </p>
          </div>
          <div className="flex flex-col gap-3 sm:flex-row">
            <div className="relative min-w-0 sm:w-72">
              <Search className="pointer-events-none absolute left-3 top-1/2 h-4 w-4 -translate-y-1/2 text-slate-400" />
              <input
                type="search"
                placeholder={t('searchCollection')}
                value={query}
                onChange={(event) => setQuery(event.target.value)}
                aria-label={t('searchGames')}
                className="w-full rounded-xl border border-slate-800 bg-slate-900 py-2.5 pl-10 pr-10 text-sm text-slate-100 outline-none transition placeholder:text-slate-400 focus:border-amber-400/60 focus:ring-2 focus:ring-amber-400/10"
              />
              {query && (
                <button
                  type="button"
                  onClick={() => setQuery('')}
                  aria-label={t('clearSearch')}
                  className="absolute right-3 top-1/2 -translate-y-1/2 text-slate-400 hover:text-white"
                >
                  <X className="h-4 w-4" />
                </button>
              )}
            </div>
            <label className="flex items-center gap-2 rounded-xl border border-slate-800 bg-slate-900 px-3 text-sm text-slate-400">
              <SlidersHorizontal className="h-4 w-4" />
              <span className="sr-only">{t('sortGames')}</span>
              <select
                value={sort}
                onChange={(event) => setSort(event.target.value as LibrarySortMode)}
                className="bg-slate-900 py-2.5 text-slate-100 outline-none"
              >
                <option className="bg-slate-900 text-slate-100" value="recent">
                  {t('recentlyAdded')}
                </option>
                <option className="bg-slate-900 text-slate-100" value="oldest">
                  {t('oldestFirst')}
                </option>
                <option className="bg-slate-900 text-slate-100" value="az">
                  {t('nameAZ')}
                </option>
                <option className="bg-slate-900 text-slate-100" value="za">
                  {t('nameZA')}
                </option>
              </select>
            </label>
          </div>
        </div>

        <div
          className="rounded-2xl border border-slate-700 bg-slate-900/80 p-3 sm:p-4"
          role="group"
          aria-label={t('filterBySystem')}
        >
          <div className="mb-3 flex items-center justify-between gap-3">
            <span className="text-xs font-bold uppercase tracking-wider text-slate-300">
              {t('filterBySystem')}
            </span>
            <span className="text-xs font-medium text-slate-400">
              {filter === 'all'
                ? t('allSystems')
                : SYSTEM_LIST.find((system) => system.id === filter)?.label}
            </span>
          </div>
          <div className="flex flex-wrap gap-2">
            <button
              type="button"
              onClick={() => setFilter('all')}
              aria-pressed={filter === 'all'}
              className={pill(filter === 'all')}
            >
              {t('allSystems')}
              <span
                className={`rounded-md px-1.5 py-0.5 text-xs tabular-nums ${
                  filter === 'all'
                    ? 'bg-slate-950/15 text-slate-950'
                    : 'bg-slate-950/50 text-slate-100'
                }`}
              >
                {countForSystem('all')}
              </span>
            </button>
            {SYSTEM_LIST.map((system) => {
              const active = filter === system.id;
              return (
                <button
                  type="button"
                  key={system.id}
                  onClick={() => setFilter(system.id)}
                  aria-pressed={active}
                  className={pill(active)}
                >
                  {system.label}
                  <span
                    className={`rounded-md px-1.5 py-0.5 text-xs tabular-nums ${
                      active ? 'bg-slate-950/15 text-slate-950' : 'bg-slate-950/50 text-slate-100'
                    }`}
                  >
                    {countForSystem(system.id)}
                  </span>
                </button>
              );
            })}
          </div>
        </div>

        {loading ? (
          <div className="grid grid-cols-1 gap-4 sm:grid-cols-2 lg:grid-cols-3 2xl:grid-cols-4">
            {Array.from({ length: 8 }, (_, index) => (
              <div
                key={index}
                className="h-56 motion-safe:animate-pulse rounded-2xl border border-slate-800 bg-slate-900/70"
              />
            ))}
          </div>
        ) : filtered.length === 0 ? (
          <div className="rounded-2xl border border-dashed border-slate-700 bg-slate-900/30 px-6 py-12 text-center sm:py-16">
            {games.length === 0 ? (
              <div className="mx-auto mb-5 flex justify-center">
                <RetroGhostMascot
                  variant="companion"
                  animated={false}
                  expression="curious"
                  pose="exploring"
                />
              </div>
            ) : (
              <div className="mx-auto mb-4 flex h-14 w-14 items-center justify-center rounded-2xl bg-slate-900 text-slate-400">
                <Search className="h-6 w-6" />
              </div>
            )}
            <h3 className="font-semibold text-slate-200">
              {games.length === 0 ? t('libraryWaiting') : t('noGamesFound')}
            </h3>
            <p className="mx-auto mt-2 max-w-md text-sm text-slate-400">
              {games.length === 0
                ? t('addRomStart', { formats: ACCEPTED_EXTENSIONS.split(',').join(', ') })
                : t('tryAnotherFilter')}
            </p>
            {games.length === 0 && (
              <button
                type="button"
                onClick={() => setAdding(true)}
                className="mt-5 inline-flex items-center gap-2 rounded-xl bg-amber-400 px-4 py-2.5 text-sm font-semibold text-slate-950 hover:bg-amber-300"
              >
                <Plus className="h-4 w-4" /> {t('addFirstGame')}
              </button>
            )}
            {(query || filter !== 'all') && (
              <button
                type="button"
                onClick={() => {
                  setQuery('');
                  setFilter('all');
                }}
                className="mt-4 block mx-auto text-sm text-amber-300 hover:text-amber-200"
              >
                {t('resetFilters')}
              </button>
            )}
          </div>
        ) : (
          <div className="grid grid-cols-1 gap-4 sm:grid-cols-2 lg:grid-cols-3 2xl:grid-cols-4">
            {filtered.map((game) => (
              <GameCard
                key={game.id}
                game={game}
                onDelete={onDelete}
                onRename={onRename}
                deleting={deletingGameId === game.id}
              />
            ))}
          </div>
        )}
      </section>
    </div>
  );
}
