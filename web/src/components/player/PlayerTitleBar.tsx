import { Link } from 'react-router-dom';
import { ArrowLeft, Gamepad2 } from 'lucide-react';
import type { SystemDef } from '../../emulator/systems';
import { useI18n } from '../../i18n/I18nProvider';
import type { useRuntimeAccess } from '../../hooks/player/useRuntimeAccess';

interface Props {
  title: string | undefined;
  system: SystemDef | null;
  gamepad: string | null;
  immersive: boolean;
  playing: boolean;
  paused: boolean;
  guest: boolean;
  runtime: ReturnType<typeof useRuntimeAccess>;
}

export default function PlayerTitleBar({
  title,
  system,
  gamepad,
  immersive,
  playing,
  paused,
  guest,
  runtime,
}: Props) {
  const { t } = useI18n();
  const { runtimeEnabled, runtimeConnecting, toggleRuntimeAccess } = runtime;

  return (
    <>
      {/* Title bar */}
      <div
        className={`bg-slate-900/90 border-b border-slate-800 flex items-center justify-between ${
          immersive ? 'px-3 py-1.5' : 'px-4 py-2.5'
        }`}
      >
        <div className="flex items-center space-x-3 min-w-0">
          {immersive && (
            <Link
              to="/"
              aria-label={t('returnLibrary')}
              title={t('returnLibrary')}
              className="inline-flex min-h-10 shrink-0 items-center gap-2 rounded-full border border-cyan-500/60 px-4 py-2 text-sm font-medium text-slate-100 transition-colors hover:border-cyan-400 hover:bg-cyan-400/10 hover:text-white focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-cyan-400 focus-visible:ring-offset-2 focus-visible:ring-offset-slate-950"
            >
              <ArrowLeft className="h-4 w-4" aria-hidden="true" />
              <span>{t('returnLibrary')}</span>
            </Link>
          )}

          <span
            className={`shrink-0 w-2.5 h-2.5 rounded-full ${
              playing && !paused ? 'bg-emerald-500 animate-pulse' : 'bg-slate-600'
            }`}
          />

          <span className="font-bold text-sm text-slate-200 truncate">{title ?? t('loading')}</span>

          {system && (
            <span className="shrink-0 bg-slate-800 text-slate-400 text-xs px-2 py-0.5 rounded font-mono">
              {system.label}
            </span>
          )}

          {gamepad && (
            <span
              className="flex shrink-0 items-center space-x-1 text-xs text-emerald-400"
              title={gamepad}
            >
              <Gamepad2 className="w-3.5 h-3.5" />
              <span className="hidden sm:inline">{t('controller')}</span>
            </span>
          )}
        </div>
        {playing && !guest && (
          <button
            type="button"
            onClick={() => void toggleRuntimeAccess()}
            disabled={runtimeConnecting}
            aria-pressed={runtimeEnabled}
            className="ml-3 shrink-0 rounded-lg border border-slate-700 px-2.5 py-1.5 text-xs font-medium text-slate-200 transition hover:border-amber-500 hover:text-amber-300 disabled:cursor-wait disabled:opacity-60"
          >
            {runtimeConnecting
              ? t('runtimeConnecting')
              : runtimeEnabled
                ? t('disableRuntimeAccess')
                : t('enableRuntimeAccess')}
          </button>
        )}
      </div>
    </>
  );
}
