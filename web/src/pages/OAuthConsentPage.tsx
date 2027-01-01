import { useEffect, useMemo, useState } from 'react';
import { Navigate, useLocation } from 'react-router-dom';
import { useAuth } from '../auth/AuthProvider';
import { useI18n } from '../i18n/I18nProvider';
import { apiRequest } from '../lib/api';
import {
  displayClientName,
  getRedirectHost,
  getSignedOAuthQuery,
  type PublicOAuthClient,
} from '../lib/oauth';

const SCOPE_LABELS: Record<string, string> = {
  openid: 'oauthScopeOpenId',
  profile: 'oauthScopeProfile',
  email: 'oauthScopeEmail',
  offline_access: 'oauthScopeOffline',
  'portalbyte:systems:read': 'oauthScopeSystems',
  'portalbyte:sessions:read': 'oauthScopeSessionsRead',
  'portalbyte:sessions:control': 'oauthScopeSessionsControl',
};

const CONTROL_SCOPE = 'portalbyte:sessions:control';

type ConsentResponse = { redirect?: boolean; url?: string };

export default function OAuthConsentPage() {
  const { user, loading } = useAuth();
  const { t } = useI18n();
  useEffect(() => {
    document.title = `${t('oauthAuthorization')} · PortalByte`;
  }, [t]);
  const location = useLocation();
  const [busy, setBusy] = useState(false);
  const [error, setError] = useState<string | null>(null);
  const params = useMemo(() => new URLSearchParams(location.search), [location.search]);
  const oauthQuery = useMemo(() => getSignedOAuthQuery(location.search), [location.search]);
  const clientId = params.get('client_id') ?? t('oauthUnknownClient');
  const scopes = (params.get('scope') ?? '').split(/\s+/).filter(Boolean);
  const redirectHost = useMemo(() => getRedirectHost(location.search), [location.search]);
  const [client, setClient] = useState<PublicOAuthClient | null>(null);
  const clientName = displayClientName(client);

  useEffect(() => {
    const id = params.get('client_id');
    if (!id || !user) return;
    let cancelled = false;
    apiRequest<PublicOAuthClient>(`auth/oauth2/public-client?client_id=${encodeURIComponent(id)}`)
      .then((result) => {
        if (!cancelled) setClient(result);
      })
      .catch(() => {
        // The consent decision still works without the display name.
      });
    return () => {
      cancelled = true;
    };
  }, [params, user]);

  if (!loading && !user) {
    return <Navigate to={{ pathname: '/login', search: location.search }} replace />;
  }

  const submit = async (accept: boolean) => {
    if (!oauthQuery) {
      setError(t('oauthMissingContinuation'));
      return;
    }
    setBusy(true);
    setError(null);
    try {
      const result = await apiRequest<ConsentResponse>('auth/oauth2/consent', {
        method: 'POST',
        body: JSON.stringify({ accept, oauth_query: oauthQuery }),
      });
      if (!result.url) throw new Error(t('oauthMissingRedirect'));
      window.location.assign(result.url);
    } catch (cause) {
      setError(cause instanceof Error ? cause.message : t('oauthSubmitFailed'));
      setBusy(false);
    }
  };

  if (loading) {
    return (
      <main
        className="flex min-h-screen items-center justify-center bg-surface text-muted"
        aria-busy="true"
      >
        {t('oauthLoading')}
      </main>
    );
  }

  return (
    <main className="flex min-h-screen items-center justify-center bg-surface p-4 text-slate-100">
      <section className="ec-panel w-full max-w-lg space-y-5 p-6">
        <div className="space-y-2">
          <p className="text-sm font-semibold text-muted">{t('oauthAuthorization')}</p>
          <h1 className="text-xl font-semibold">{t('oauthAllowClient')}</h1>
          <p className="text-sm text-slate-300">
            {clientName ? (
              <>
                {t('oauthCallingItself')}{' '}
                <span className="break-words font-semibold text-slate-100">“{clientName}”</span>
              </>
            ) : (
              <>{t('oauthTheClient')}</>
            )}{' '}
            <span className="break-all font-mono text-xs text-slate-400">({clientId})</span>{' '}
            {t('oauthClientRequest')}
          </p>
          {redirectHost && (
            <p className="text-sm text-slate-300">
              {t('oauthReturnTo')}{' '}
              <span className="break-all font-mono text-slate-100">{redirectHost}</span>.
            </p>
          )}
          <p role="note" className="ec-notice px-3 py-2 text-xs text-amber-200">
            {t('oauthUnverifiedWarning')}
          </p>
        </div>

        <div className="space-y-3">
          <h2 className="text-sm font-semibold">{t('oauthPermissions')}</h2>
          {scopes.length > 0 ? (
            <ul className="space-y-2">
              {scopes.map((scope) => (
                <li
                  key={scope}
                  className={
                    'rounded border border-line bg-surface p-3 ' +
                    (scope === CONTROL_SCOPE ? 'border-amber-500/60' : '')
                  }
                >
                  <p className="text-sm font-medium">
                    {t(SCOPE_LABELS[scope] ?? 'oauthScopeOther')}
                  </p>
                  <p className="mt-1 break-all font-mono text-xs text-muted">{scope}</p>
                </li>
              ))}
            </ul>
          ) : (
            <p className="text-sm text-slate-400">{t('oauthNoScopes')}</p>
          )}
        </div>

        <p className="text-xs text-slate-400">{t('oauthControlNotice')}</p>

        {error && (
          <p role="alert" className="ec-notice ec-notice--error px-3 py-2 text-sm">
            {error}
          </p>
        )}

        <div className="flex flex-col-reverse gap-3 sm:flex-row sm:justify-end">
          <button
            type="button"
            className="ec-button-secondary px-4 py-2"
            disabled={busy}
            onClick={() => void submit(false)}
          >
            {t('oauthDeny')}
          </button>
          <button
            type="button"
            className="ec-button-primary px-4 py-2"
            disabled={busy}
            onClick={() => void submit(true)}
          >
            {busy ? t('oauthContinuing') : t('oauthAllowAccess')}
          </button>
        </div>
      </section>
    </main>
  );
}
