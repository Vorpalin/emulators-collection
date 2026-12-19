import { useState } from 'react';
import { Navigate, useLocation } from 'react-router-dom';
import { useAuth } from '../auth/AuthProvider';
import { appUrl } from '../lib/redirect';
import { useI18n } from '../i18n/I18nProvider';
import { useTheme } from '../theme/ThemeProvider';
import LanguageSwitcher from '../components/LanguageSwitcher';
import RetroGhostMascot from '../components/RetroGhostMascot';

export default function LoginPage() {
  const { user, loading } = useAuth();
  const { t } = useI18n();
  const { resolvedTheme } = useTheme();
  const location = useLocation();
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
      const response = await fetch('/api/auth/sign-in/social', {
        method: 'POST',
        credentials: 'include',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ provider: 'google', callbackURL: appUrl(from) }),
      });
      const result = (await response.json().catch(() => null)) as
        | { url?: string; error?: { message?: string }; message?: string }
        | null;

      if (!response.ok || !result?.url) {
        throw new Error(result?.error?.message ?? result?.message ?? 'Google sign-in could not be started.');
      }
      window.location.assign(result.url);
    } catch (cause) {
      setError(cause instanceof Error ? cause.message : t('authFailed'));
      setBusy(false);
    }
  };

  return (
    <main className="flex min-h-screen flex-col items-center justify-center gap-2 p-4 lg:flex-row lg:gap-10">
      <div className="flex w-full max-w-sm justify-center lg:w-auto lg:max-w-none">
        <RetroGhostMascot variant="companion" animated={false} expression="curious" pose="exploring" />
      </div>
      <div className="fixed right-4 top-4 z-10">
        <LanguageSwitcher />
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
          <p className="text-center text-sm text-slate-400">
            Sign in securely with your Google account to access your profile and settings.
          </p>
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
          <svg aria-hidden="true" viewBox="0 0 48 48" className="h-5 w-5">
            <path fill="#EA4335" d="M24 9.5c3.54 0 6.71 1.22 9.21 3.6l6.85-6.85C35.9 2.38 30.47 0 24 0 14.62 0 6.51 5.38 2.01 13.22l7.98 6.19C11.88 13.72 17.45 9.5 24 9.5Z" />
            <path fill="#4285F4" d="M46.98 24.55c0-1.57-.15-3.09-.38-4.55H24v9.02h12.94c-.58 2.96-2.26 5.48-4.76 7.18l7.73 6C44.42 37.99 46.98 31.9 46.98 24.55Z" />
            <path fill="#FBBC05" d="M9.99 28.59A14.4 14.4 0 0 1 9.22 24c0-1.59.27-3.13.76-4.59L2.01 13.22A23.9 23.9 0 0 0 0 24c0 3.87.93 7.52 2.57 10.78l7.42-6.19Z" />
            <path fill="#34A853" d="M24 48c6.48 0 11.93-2.13 15.91-5.8l-7.73-6c-2.14 1.44-4.88 2.3-8.18 2.3-6.55 0-12.12-4.22-14.01-10.09l-7.98 6.19C6.51 42.62 14.62 48 24 48Z" />
          </svg>
          {busy ? '…' : 'Continue with Google'}
        </button>
      </section>
    </main>
  );
}
