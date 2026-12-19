import { useEffect, useRef, useState, type FormEvent } from 'react';
import { Link, useNavigate } from 'react-router-dom';
import { Eye, EyeOff } from 'lucide-react';
import { supabase } from '../lib/supabase';
import { useI18n } from '../i18n/I18nProvider';
import { useTheme } from '../theme/ThemeProvider';
import LanguageSwitcher from '../components/LanguageSwitcher';
import RetroGhostMascot from '../components/RetroGhostMascot';

/**
 * ResetPasswordPage component provides a user interface for users to reset their password. It verifies the validity of the reset link, allows users to enter a new password, and handles the submission of the new password to update the user's account.
 * It also manages the state of the form inputs, displays appropriate messages based on the link validity and submission status, and redirects users upon successful password update.
 * @returns A React component that renders the reset password page.
 */
export default function ResetPasswordPage() {
  const navigate = useNavigate();
  const { t } = useI18n();
  const { resolvedTheme } = useTheme();
  const horizontalLogo =
    resolvedTheme === 'light' ? 'logo-horizontal-light.svg' : 'logo-horizontal-transparent.svg';

  const [linkValid, setLinkValid] = useState<boolean | null>(null);
  const [password, setPassword] = useState('');
  const [confirm, setConfirm] = useState('');
  const [showPassword, setShowPassword] = useState(false);
  const [busy, setBusy] = useState(false);
  const [error, setError] = useState<string | null>(null);
  const [done, setDone] = useState(false);

  const verifyStarted = useRef(false);

  useEffect(() => {
    const params = new URLSearchParams(window.location.search);
    const tokenHash = params.get('token_hash');
    if (!tokenHash || params.get('type') !== 'recovery') return;

    if (verifyStarted.current) return;
    verifyStarted.current = true;

    supabase.auth
      .verifyOtp({ token_hash: tokenHash, type: 'recovery' })
      .then(({ error }) => {
        window.history.replaceState({}, '', window.location.pathname);
        setLinkValid(!error);
      })
      .catch(() => {
        setLinkValid(false);
      });
  }, []);

  useEffect(() => {
    let active = true;

    supabase.auth.getSession().then(({ data }) => {
      if (!active) return;
      if (new URLSearchParams(window.location.search).has('token_hash')) return;
      setLinkValid(!!data.session);
    });

    const { data: sub } = supabase.auth.onAuthStateChange((event) => {
      if (event === 'PASSWORD_RECOVERY' && active) setLinkValid(true);
    });

    return () => {
      active = false;
      sub.subscription.unsubscribe();
    };
  }, []);

  const onSubmit = async (e: FormEvent) => {
    e.preventDefault();
    setError(null);

    if (password !== confirm) {
      setError(t('passwordsMismatch'));
      return;
    }

    setBusy(true);

    try {
      const { error: err } = await supabase.auth.updateUser({ password });

      if (err) {
        setError(err.message);
        return;
      }

      setDone(true);
      setTimeout(() => navigate('/', { replace: true }), 1500);
    } catch (e) {
      setError(e instanceof Error ? e.message : t('unableUpdatePassword'));
    } finally {
      setBusy(false);
    }
  };

  const input = 'ec-field';

  return (
    <main className="flex min-h-screen flex-col items-center justify-center gap-2 p-4 lg:flex-row lg:gap-10">
      <div className="flex w-full max-w-sm justify-center lg:w-auto lg:max-w-none">
        <RetroGhostMascot
          variant="companion"
          animated={false}
          expression={
            done ? 'happy' : linkValid === false ? 'sad' : linkValid ? 'focused' : 'curious'
          }
          pose={done ? 'celebrating' : linkValid === false ? 'resting' : 'exploring'}
        />
      </div>
      <div className="fixed right-4 top-4 z-10">
        <LanguageSwitcher />
      </div>
      <form onSubmit={onSubmit} className="ec-panel w-full max-w-sm space-y-4 p-6 shadow-2xl">
        <div className="space-y-3">
          <img
            src={`${import.meta.env.BASE_URL}brand/${horizontalLogo}`}
            alt="Emulators Collection — Play the classics. Relive the experience."
            width="1000"
            height="260"
            className="mx-auto h-auto w-full max-w-[320px]"
          />
          <p className="text-center text-sm text-slate-400">{t('chooseNewPassword')}</p>
        </div>

        {linkValid === null && (
          <p role="status" aria-live="polite" className="ec-notice px-3 py-2 text-sm">
            {t('checkingLink')}
          </p>
        )}

        {linkValid === false && (
          <>
            <p role="alert" className="ec-notice ec-notice--error px-3 py-2 text-sm">
              {t('invalidResetLink')}
            </p>
            <Link to="/login" className="ec-button-primary w-full">
              {t('backToSignIn')}
            </Link>
          </>
        )}

        {linkValid && !done && (
          <>
            <div className="relative">
              <input
                type={showPassword ? 'text' : 'password'}
                required
                minLength={6}
                id="new-password"
                name="new-password"
                autoComplete="new-password"
                placeholder={t('newPassword')}
                aria-label={t('newPassword')}
                value={password}
                onChange={(e) => setPassword(e.target.value)}
                className={`${input} pr-12`}
              />
              <button
                type="button"
                onClick={() => setShowPassword((visible) => !visible)}
                className="ec-icon-button absolute right-1 top-1/2 -translate-y-1/2 p-2.5"
                aria-label={showPassword ? t('hidePassword') : t('showPassword')}
              >
                {showPassword ? <EyeOff className="w-4 h-4" /> : <Eye className="w-4 h-4" />}
              </button>
            </div>

            <input
              type={showPassword ? 'text' : 'password'}
              required
              minLength={6}
              id="confirm-password"
              name="confirm-password"
              autoComplete="new-password"
              placeholder={t('confirmPassword')}
              aria-label={t('confirmPassword')}
              value={confirm}
              onChange={(e) => setConfirm(e.target.value)}
              className={input}
            />

            {error && (
              <p role="alert" className="ec-notice ec-notice--error px-3 py-2 text-sm">
                {error}
              </p>
            )}

            <button type="submit" disabled={busy} className="ec-button-primary w-full">
              {busy ? '…' : t('updatePassword')}
            </button>
          </>
        )}

        {done && (
          <p role="status" aria-live="polite" className="ec-notice px-3 py-2 text-sm">
            {t('passwordUpdated')}
          </p>
        )}
      </form>
    </main>
  );
}
