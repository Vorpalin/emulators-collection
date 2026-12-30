import { useEffect, useMemo, useRef, useState, type FormEvent } from 'react';
import { Link } from 'react-router-dom';
import { AlertCircle, Plus, Search, X, SlidersHorizontal } from 'lucide-react';
import AddGameForm from '../components/AddGameForm';
import GameCard from '../components/GameCard';
import LibraryBackup from '../components/LibraryBackup';
import { useGames } from '../hooks/useGames';
import { ACCEPTED_EXTENSIONS, SYSTEM_LIST, type SystemId } from '../emulator/systems';
import type { Game } from '../types';
import { filterAndSortGames, type LibrarySortMode } from '../lib/gameLibrary';
import { useI18n } from '../i18n/I18nProvider';
import { toErrorMessage } from '../lib/errorMessage';
import RetroGhostMascot from '../components/RetroGhostMascot';

export default function LibraryPage() {
  const { games, loading, error, add, rename, remove, refresh } = useGames();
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
    `ec-filter-chip inline-flex min-h-10 items-center gap-2 rounded-xl border px-3.5 py-2 text-sm font-semibold whitespace-nowrap transition-colors focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-amber-400 focus-visible:ring-offset-2 focus-visible:ring-offset-slate-950 ${
      active
        ? 'border-amber-300 bg-amber-400 text-slate-950 shadow-md shadow-amber-950/30'
        : 'border-slate-600 bg-slate-800 text-slate-100 hover:border-slate-400 hover:bg-slate-700'
    }`;

  return (
    <div className="space-y-8">
      <section className="arcade-hero relative isolate overflow-hidden rounded-3xl border border-amber-400/15 bg-[var(--brand-midnight)] p-6 shadow-2xl shadow-black/10 sm:p-8 lg:p-10">
        <div className="relative flex flex-col justify-between gap-6 md:flex-row md:items-center">
          <div className="max-w-2xl">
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
          <div className="flex flex-wrap items-center justify-between gap-3 md:justify-end">
            {games.length > 0 && (
              <RetroGhostMascot
                variant="companion"
                animated={false}
                expression="happy"
                pose="neutral"
              />
            )}
            <button
              type="button"
              onClick={() => setAdding((value) => !value)}
              aria-expanded={adding}
              aria-controls="add-game-form"
              className="ec-button-primary min-h-12 shrink-0 px-5 py-3 shadow-lg shadow-amber-500/15 motion-safe:hover:-translate-y-0.5"
            >
              <Plus className="h-4 w-4" /> {adding ? t('closeUpload') : t('addGame')}
            </button>
          </div>
        </div>
      </section>

      <section className="relative overflow-hidden rounded-2xl border border-cyan-400/20 bg-gradient-to-br from-[#10152d] via-[#11112a] to-[#07070f] p-5 shadow-lg shadow-cyan-950/10 sm:flex sm:items-center sm:justify-between sm:gap-6 sm:p-7">
        <div className="max-w-2xl">
          <p className="text-xs font-semibold uppercase tracking-[0.22em] text-cyan-300">
            PortalByte Original
          </p>
          <h2 className="mt-2 text-2xl font-bold tracking-tight text-white sm:text-3xl">
            PortalByte Origins
          </h2>
          <p className="mt-2 text-sm leading-6 text-slate-300">
            Explore a mysterious digital world. Switch between Dormant and Awake to reveal the path
            forward.
          </p>
        </div>
        <Link
          to="/origins"
          className="mt-5 inline-flex min-h-11 shrink-0 items-center justify-center rounded-xl border border-cyan-300/40 bg-cyan-300 px-5 py-3 text-sm font-bold text-slate-950 shadow-lg shadow-cyan-950/20 transition hover:bg-cyan-200 focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-cyan-200 focus-visible:ring-offset-2 focus-visible:ring-offset-slate-950 sm:mt-0"
        >
          Play Origins
        </Link>
      </section>

      {adding && <AddGameForm onSubmit={add} onCancel={() => setAdding(false)} />}

      <dialog
        ref={dialogRef}
        aria-labelledby="library-action-title"
        onCancel={(event) => {
          event.preventDefault();
          closeDialog();
        }}
        className="ec-library-dialog w-[min(100%-2rem,28rem)] rounded-2xl p-6 shadow-2xl backdrop:bg-slate-950/70"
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
                    className="ec-field mt-2"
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
                className="ec-button-secondary rounded-lg px-4 py-2 text-sm"
              >
                {t('cancel')}
              </button>
              <button
                type="submit"
                disabled={dialogAction.kind === 'delete' && deletingGameId !== null}
                className={`rounded-lg px-4 py-2 text-sm font-semibold focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-amber-400 ${
                  dialogAction.kind === 'delete' ? 'ec-button-danger' : 'ec-button-primary'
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
          className="ec-notice ec-notice--error flex items-center gap-3 px-4 py-3 text-sm"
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

      <LibraryBackup canExport={games.length > 0} onImported={refresh} onError={setActionError} />

      <section className="ec-library-section space-y-4" aria-busy={loading}>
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
                className="ec-field ec-field--search py-2.5"
              />
              {query && (
                <button
                  type="button"
                  onClick={() => setQuery('')}
                  aria-label={t('clearSearch')}
                  className="ec-icon-button absolute right-1 top-1/2 -translate-y-1/2"
                >
                  <X className="h-4 w-4" />
                </button>
              )}
            </div>
            <label className="ec-library-sort flex items-center gap-2 rounded-xl px-3 text-sm">
              <SlidersHorizontal className="h-4 w-4" />
              <span className="sr-only">{t('sortGames')}</span>
              <select
                value={sort}
                onChange={(event) => setSort(event.target.value as LibrarySortMode)}
                className="ec-player-select max-w-none border-0 bg-transparent py-2.5"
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
          className="ec-library-filters rounded-2xl p-3 sm:p-4"
          role="group"
          aria-label={t('filterBySystem')}
        >
          <div className="mb-3 flex items-center justify-between gap-3">
            <span className="text-sm font-semibold text-slate-200">{t('filterBySystem')}</span>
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
          <div
            role="status"
            aria-label={t('loadingCollection')}
            className="grid grid-cols-1 gap-4 sm:grid-cols-2 lg:grid-cols-3 2xl:grid-cols-4"
          >
            {Array.from({ length: 8 }, (_, index) => (
              <div
                key={index}
                className="ec-library-skeleton h-56 rounded-2xl"
                aria-hidden="true"
              />
            ))}
          </div>
        ) : filtered.length === 0 ? (
          <div className="ec-library-empty rounded-2xl border-dashed px-6 py-12 text-center sm:py-16">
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
              <div className="ec-library-empty-icon mx-auto mb-4 flex h-14 w-14 items-center justify-center rounded-2xl">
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
                className="ec-button-primary mx-auto mt-5 px-4 py-2.5 text-sm"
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
                className="ec-library-reset mx-auto mt-4 block text-sm"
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
