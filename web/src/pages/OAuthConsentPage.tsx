import { useEffect, useMemo, useState } from 'react';
import { Navigate, useLocation } from 'react-router-dom';
import { useAuth } from '../auth/AuthProvider';
import { apiRequest } from '../lib/api';
import {
  displayClientName,
  getRedirectHost,
  getSignedOAuthQuery,
  type PublicOAuthClient,
} from '../lib/oauth';

const SCOPE_LABELS: Record<string, string> = {
  openid: 'Verify your PortalByte account identity',
  profile: 'Read your basic account profile',
  email: 'Read your account email address',
  offline_access: 'Maintain access using refresh tokens',
  'portalbyte:systems:read': 'List supported emulator systems and their controls',
  'portalbyte:sessions:read': 'Read the status and runtime events of sessions you own',
  'portalbyte:sessions:control': 'Control an emulator session you explicitly exposed to MCP',
};

const CONTROL_SCOPE = 'portalbyte:sessions:control';

type ConsentResponse = { redirect?: boolean; url?: string };

export default function OAuthConsentPage() {
  const { user, loading } = useAuth();
  const location = useLocation();
  const [busy, setBusy] = useState(false);
  const [error, setError] = useState<string | null>(null);
  const params = useMemo(() => new URLSearchParams(location.search), [location.search]);
  const oauthQuery = useMemo(() => getSignedOAuthQuery(location.search), [location.search]);
  const clientId = params.get('client_id') ?? 'Unknown OAuth client';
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
      setError(
        'The authorization request is missing its signed continuation data. Restart the connection from your MCP client.',
      );
      return;
    }
    setBusy(true);
    setError(null);
    try {
      const result = await apiRequest<ConsentResponse>('auth/oauth2/consent', {
        method: 'POST',
        body: JSON.stringify({ accept, oauth_query: oauthQuery }),
      });
      if (!result.url)
        throw new Error('The authorization server did not return a continuation URL.');
      window.location.assign(result.url);
    } catch (cause) {
      setError(cause instanceof Error ? cause.message : 'Could not submit your consent.');
      setBusy(false);
    }
  };

  if (loading) {
    return (
      <main
        className="flex min-h-screen items-center justify-center bg-slate-950 text-slate-200"
        aria-busy="true"
      >
        Loading…
      </main>
    );
  }

  return (
    <main className="flex min-h-screen items-center justify-center bg-slate-950 p-4 text-slate-100">
      <section className="ec-panel w-full max-w-lg space-y-5 p-6">
        <div className="space-y-2">
          <p className="text-xs font-semibold uppercase tracking-widest text-cyan-400">
            PortalByte authorization
          </p>
          <h1 className="text-xl font-semibold">Allow this MCP client?</h1>
          <p className="text-sm text-slate-300">
            {clientName ? (
              <>
                An application calling itself{' '}
                <span className="break-words font-semibold text-slate-100">“{clientName}”</span>
              </>
            ) : (
              <>The client</>
            )}{' '}
            <span className="break-all font-mono text-xs text-slate-400">({clientId})</span> is
            requesting access to your PortalByte account.
          </p>
          {redirectHost && (
            <p className="text-sm text-slate-300">
              After you decide, you will be sent back to{' '}
              <span className="break-all font-mono text-slate-100">{redirectHost}</span>.
            </p>
          )}
          <p role="note" className="ec-notice px-3 py-2 text-xs text-amber-200">
            PortalByte has not verified this application. The name above is chosen by the
            application itself. Only continue if you just started this connection from that
            application.
          </p>
        </div>

        <div className="space-y-3">
          <h2 className="text-sm font-semibold">Requested permissions</h2>
          {scopes.length > 0 ? (
            <ul className="space-y-2">
              {scopes.map((scope) => (
                <li
                  key={scope}
                  className={
                    'rounded border bg-slate-900/70 p-3 ' +
                    (scope === CONTROL_SCOPE ? 'border-amber-500/60' : 'border-slate-700')
                  }
                >
                  <p className="text-sm font-medium">
                    {SCOPE_LABELS[scope] ?? 'Additional OAuth permission'}
                  </p>
                  <p className="mt-1 break-all font-mono text-xs text-slate-400">{scope}</p>
                </li>
              ))}
            </ul>
          ) : (
            <p className="text-sm text-slate-400">
              No scopes were included in the displayed request.
            </p>
          )}
        </div>

        <p className="text-xs text-slate-400">
          Emulator control is available only for sessions you explicitly expose to MCP. While an
          agent is in control, the player shows a banner with a button to revoke it immediately.
        </p>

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
            Deny
          </button>
          <button
            type="button"
            className="ec-button-primary px-4 py-2"
            disabled={busy}
            onClick={() => void submit(true)}
          >
            {busy ? 'Continuing…' : 'Allow access'}
          </button>
        </div>
      </section>
    </main>
  );
}
