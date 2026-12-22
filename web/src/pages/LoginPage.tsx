import { useState } from 'react';
import { Navigate, useLocation, useNavigate } from 'react-router-dom';
import { useAuth } from '../auth/AuthProvider';
import { apiRequest } from '../lib/api';
import { appUrl } from '../lib/redirect';
import { getSignedOAuthQuery } from '../lib/oauth';
import { useI18n } from '../i18n/I18nProvider';
import { useTheme } from '../theme/ThemeProvider';
import LanguageSelector from '../components/LanguageSelector';
import RetroGhostMascot from '../components/RetroGhostMascot';

export default function LoginPage() {
  const { user, loading } = useAuth();
  const { t } = useI18n();
  const { resolvedTheme } = useTheme();
  const location = useLocation();
  const navigate = useNavigate();
  const from = (location.state as { from?: string } | null)?.from ?? '/';
  const horizontalLogo =
    resolvedTheme === 'light' ? 'logo-horizontal-light.svg' : 'logo-horizontal-transparent.svg';

  const [busy, setBusy] = useState(false);
  const [error, setError] = useState<string | null>(null);

  if (!loading && user) return <Navigate to={from} replace />;

  const signInWithGoogle = async () => {
    setBusy(true);
    setError(null);
    try {
      const oauthQuery = getSignedOAuthQuery(location.search);
      const result = await apiRequest<{ url?: string }>('auth/sign-in/social', {
        method: 'POST',
        body: JSON.stringify({
          provider: 'google',
          callbackURL: appUrl(from),
          ...(oauthQuery ? { oauth_query: oauthQuery } : {}),
        }),
      });
      if (!result.url) throw new Error('Google sign-in could not be started.');
      window.location.assign(result.url);
    } catch (cause) {
      setError(cause instanceof Error ? cause.message : t('authFailed'));
      setBusy(false);
    }
  };

  return (
    <main className="flex min-h-screen flex-col items-center justify-center gap-2 p-4 lg:flex-row lg:gap-10">
      <div className="flex w-full max-w-sm justify-center lg:w-auto lg:max-w-none">
        <RetroGhostMascot
          variant="companion"
          animated={false}
          expression="curious"
          pose="exploring"
        />
      </div>
      <div className="fixed right-4 top-4 z-10">
        <LanguageSelector id="login-language-preference" />
      </div>
      <section className="ec-panel w-full max-w-sm space-y-5 p-6 shadow-2xl">
        <div className="space-y-3">
          <img
            src={`${import.meta.env.BASE_URL}brand/${horizontalLogo}`}
            alt="PortalByte — Play the classics. Relive the experience."
            width="1000"
            height="260"
            className="mx-auto h-auto w-full max-w-[320px]"
          />
          <h1 className="text-center text-sm font-semibold text-slate-300">{t('signIn')}</h1>
          <p className="text-center text-sm text-slate-400">{t('googleSignInDescription')}</p>
        </div>

        {error && (
          <p role="alert" className="ec-notice ec-notice--error px-3 py-2 text-sm">
            {error}
          </p>
        )}

        <button
          type="button"
          onClick={() => void signInWithGoogle()}
          disabled={busy || loading}
          className="ec-button-primary flex w-full items-center justify-center gap-3 py-3"
        >
          <span className="text-xl font-bold text-blue-500" aria-hidden="true">
            G
          </span>
          {busy ? '…' : t('googleSignIn')}
        </button>
        <button
          type="button"
          onClick={() => navigate('/')}
          className="w-full rounded-xl border border-slate-700 px-4 py-3 text-sm font-semibold text-slate-300 transition hover:border-slate-500 hover:bg-slate-800/60 hover:text-white"
        >
          {t('continueWithoutAccount')}
        </button>
      </section>
    </main>
  );
}
