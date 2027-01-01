import { useEffect, useState } from 'react';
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
  const { t, language } = useI18n();
  useEffect(() => {
    document.title = `${t('signIn')} · PortalByte`;
  }, [t]);
  const { resolvedTheme } = useTheme();
  const location = useLocation();
  const navigate = useNavigate();
  const from = (location.state as { from?: string } | null)?.from ?? '/';
  const horizontalLogo =
    language === 'fr'
      ? resolvedTheme === 'light'
        ? 'logo-horizontal-light-fr.svg'
        : 'logo-horizontal-transparent-fr.svg'
      : resolvedTheme === 'light'
        ? 'logo-horizontal-light.svg'
        : 'logo-horizontal-transparent.svg';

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
            alt={
              language === 'fr'
                ? "PortalByte — Jouez aux classiques. Revivez l'expérience."
                : 'PortalByte — Play the classics. Relive the experience.'
            }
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
          className="flex w-full items-center justify-center gap-3 rounded-xl border border-[#747775] bg-[#ffffff] px-4 py-3 text-sm font-medium text-[#1f1f1f] focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-amber-400 disabled:opacity-60"
        >
          <svg viewBox="0 0 48 48" className="h-5 w-5" aria-hidden="true" focusable="false">
            <path
              fill="#EA4335"
              d="M24 9.5c3.54 0 6.71 1.22 9.21 3.6l6.85-6.85C35.9 2.38 30.47 0 24 0 14.62 0 6.51 5.38 2.56 13.22l7.98 6.19C12.43 13.72 17.74 9.5 24 9.5z"
            />
            <path
              fill="#4285F4"
              d="M46.98 24.55c0-1.57-.15-3.09-.38-4.55H24v9.02h12.94c-.58 2.96-2.26 5.48-4.78 7.18l7.73 6c4.51-4.18 7.09-10.36 7.09-17.65z"
            />
            <path
              fill="#FBBC05"
              d="M10.53 28.59c-.48-1.45-.76-2.99-.76-4.59s.27-3.14.76-4.59l-7.98-6.19C.92 16.46 0 20.12 0 24c0 3.88.92 7.54 2.56 10.78l7.97-6.19z"
            />
            <path
              fill="#34A853"
              d="M24 48c6.48 0 11.93-2.13 15.89-5.81l-7.73-6c-2.15 1.45-4.92 2.3-8.16 2.3-6.26 0-11.57-4.22-13.47-9.91l-7.98 6.19C6.51 42.62 14.62 48 24 48z"
            />
          </svg>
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
