import { useI18n } from '../../i18n/I18nProvider';
import type { useRuntimeAccess } from '../../hooks/player/useRuntimeAccess';

export default function RuntimeBanners({
  runtime,
}: {
  runtime: ReturnType<typeof useRuntimeAccess>;
}) {
  const { t } = useI18n();
  const {
    runtimeEnabled,
    runtimeSessionId,
    sessionIdCopied,
    agentLease,
    revokingLease,
    copySessionId,
    revokeAgentControl,
  } = runtime;

  return (
    <>
      {runtimeEnabled && runtimeSessionId && (
        <div className="flex items-center justify-between gap-3 border-b border-slate-800 bg-slate-900/60 px-4 py-2 text-xs text-slate-300">
          <span className="min-w-0">
            {t('mcpSessionId')}{' '}
            <code className="select-all break-all font-mono text-slate-100">
              {runtimeSessionId}
            </code>
          </span>
          <button
            type="button"
            onClick={() => void copySessionId()}
            className="shrink-0 rounded-md border border-slate-700 px-2 py-1 font-medium text-slate-200 transition hover:border-amber-500 hover:text-amber-300"
          >
            {sessionIdCopied ? t('sessionIdCopied') : t('copySessionId')}
          </button>
        </div>
      )}

      {runtimeEnabled && agentLease && (
        <div
          role="status"
          aria-live="polite"
          className="flex items-center justify-between gap-3 border-b border-amber-500/30 bg-amber-500/10 px-4 py-2 text-xs text-amber-200"
        >
          <span className="min-w-0 truncate">
            {t('agentControlActive')}
            <span className="ml-1 font-mono text-amber-300/70" title={agentLease.controller_id}>
              ({agentLease.controller_id.replace(/^mcp-client:/, '').slice(0, 8)})
            </span>
          </span>
          <button
            type="button"
            onClick={() => void revokeAgentControl()}
            disabled={revokingLease}
            className="shrink-0 rounded-md border border-amber-500/50 px-2 py-1 font-medium text-amber-100 transition hover:bg-amber-500/20 disabled:cursor-wait disabled:opacity-60"
          >
            {revokingLease ? t('agentControlRevoking') : t('revokeAgentControl')}
          </button>
        </div>
      )}
    </>
  );
}
