import { useEffect, useRef, useState, type FormEvent } from 'react';
import { Link, useNavigate } from 'react-router-dom';
import { Cpu, Eye, EyeOff } from 'lucide-react';
import { supabase } from '../lib/supabase';
import { useI18n } from '../i18n/I18nProvider';
import LanguageSwitcher from '../components/LanguageSwitcher';

/**
 * ResetPasswordPage component provides a user interface for users to reset their password. It verifies the validity of the reset link, allows users to enter a new password, and handles the submission of the new password to update the user's account.
 * It also manages the state of the form inputs, displays appropriate messages based on the link validity and submission status, and redirects users upon successful password update.
 * @returns A React component that renders the reset password page.
 */
export default function ResetPasswordPage() {
  const navigate = useNavigate();
  const { t } = useI18n();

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

  const input =
    'w-full bg-slate-950 border border-slate-800 rounded-lg px-3 py-2 text-sm text-slate-200 placeholder:text-slate-400 focus:outline-none focus:border-cyan-500 focus-visible:ring-2 focus-visible:ring-cyan-400 transition';

  return (
    <div className="min-h-screen bg-slate-950 flex items-center justify-center p-4">
      <div className="fixed right-4 top-4 z-10">
        <LanguageSwitcher />
      </div>
      <form
        onSubmit={onSubmit}
        className="w-full max-w-sm bg-slate-900 border border-slate-800 rounded-2xl p-6 space-y-4 shadow-2xl"
      >
        <div className="flex items-center space-x-3">
          <div className="bg-gradient-to-tr from-cyan-500 to-purple-600 p-2 rounded-xl">
            <Cpu className="w-6 h-6 text-white" />
          </div>
          <div>
            <h1 className="font-extrabold tracking-wider text-white">EMULATORS COLLECTION</h1>
            <p className="text-xs text-slate-400">{t('chooseNewPassword')}</p>
          </div>
        </div>

        {linkValid === null && <p className="text-sm text-slate-400">{t('checkingLink')}</p>}

        {linkValid === false && (
          <>
            <p className="text-sm text-rose-400">{t('invalidResetLink')}</p>
            <Link
              to="/login"
              className="block w-full text-center bg-gradient-to-r from-cyan-500 to-blue-600 hover:from-cyan-400 hover:to-blue-500 text-slate-950 font-semibold py-2.5 rounded-xl transition"
            >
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
                className="absolute right-1 top-1/2 -translate-y-1/2 rounded-lg p-2.5 text-slate-400 transition hover:text-slate-300 focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-cyan-400"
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
              <p role="alert" className="text-sm text-rose-400">
                {error}
              </p>
            )}

            <button
              type="submit"
              disabled={busy}
              className="w-full bg-gradient-to-r from-cyan-500 to-blue-600 hover:from-cyan-400 hover:to-blue-500 disabled:opacity-60 text-slate-950 font-semibold py-2.5 rounded-xl transition"
            >
              {busy ? '…' : t('updatePassword')}
            </button>
          </>
        )}

        {done && (
          <p role="status" aria-live="polite" className="text-sm text-emerald-400">
            {t('passwordUpdated')}
          </p>
        )}
      </form>
    </div>
  );
}
