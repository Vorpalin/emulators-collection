import { useEffect, useRef, useState } from 'react';
import { NavLink, Outlet, Link } from 'react-router-dom';
import {
  FolderOpen,
  Gamepad2,
  LogIn,
  LogOut,
  Menu,
  X,
  ChevronRight,
  ChevronDown,
  Sun,
  Moon,
  Monitor,
  Languages,
} from 'lucide-react';
import { useAuth } from '../auth/AuthProvider';
import { ACCOUNTS_ENABLED } from '../lib/config';
import { useProfile } from '../hooks/useProfile';
import { useTheme } from '../theme/ThemeProvider';
import { useI18n } from '../i18n/I18nProvider';

const GithubMark = ({ className }: { className?: string }) => (
  <svg viewBox="0 0 24 24" className={className} fill="currentColor" aria-hidden="true">
    <path d="M12 .5C5.65.5.5 5.65.5 12c0 5.08 3.29 9.39 7.86 10.91.58.1.79-.25.79-.56v-2.17c-3.2.7-3.88-1.36-3.88-1.36-.53-1.34-1.28-1.7-1.28-1.7-1.05-.72.08-.71.08-.71 1.16.08 1.77 1.19 1.77 1.19 1.03 1.76 2.7 1.25 3.36.96.1-.75.4-1.25.73-1.54-2.56-.29-5.25-1.28-5.25-5.7 0-1.26.45-2.29 1.19-3.1-.12-.29-.52-1.47.11-3.06 0 0 .97-.31 3.17 1.18a11.02 11.02 0 0 1 5.78 0c2.2-1.49 3.17-1.18 3.17-1.18.63 1.59.23 2.77.11 3.06.74.81 1.19 1.84 1.19 3.1 0 4.43-2.69 5.41-5.26 5.69.41.35.78 1.06.78 2.14v3.2c0 .31.21.67.8.56A11.51 11.51 0 0 0 23.5 12C23.5 5.65 18.35.5 12 .5Z" />
  </svg>
);

const tabClass = ({ isActive }: { isActive: boolean }) =>
  `flex items-center gap-2 rounded-xl px-3.5 py-2 text-sm font-medium transition-all focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-amber-400 ${
    isActive
      ? 'bg-amber-400/10 text-amber-400 ring-1 ring-amber-400/20'
      : 'text-slate-400 hover:bg-slate-800/70 hover:text-slate-100'
  }`;

export default function Layout() {
  const { user, signOut, guest } = useAuth();
  const { username } = useProfile();
  const { theme, resolvedTheme, setTheme } = useTheme();
  const { language, setLanguage, t } = useI18n();
  const horizontalLogo =
    resolvedTheme === 'light' ? 'logo-horizontal-light.svg' : 'logo-horizontal-transparent.svg';
  const [mobileMenuOpen, setMobileMenuOpen] = useState(false);
  const menuButtonRef = useRef<HTMLButtonElement>(null);

  useEffect(() => {
    if (!mobileMenuOpen) return;

    const onKeyDown = (event: KeyboardEvent) => {
      if (event.key !== 'Escape') return;

      setMobileMenuOpen(false);
      menuButtonRef.current?.focus();
    };

    window.addEventListener('keydown', onKeyDown);
    return () => window.removeEventListener('keydown', onKeyDown);
  }, [mobileMenuOpen]);

  const navigation = (
    <>
      <NavLink to="/" end className={tabClass} onClick={() => setMobileMenuOpen(false)}>
        <FolderOpen className="h-4 w-4" /> {t('library')}
      </NavLink>
      <NavLink to="/controls" className={tabClass} onClick={() => setMobileMenuOpen(false)}>
        <Gamepad2 className="h-4 w-4" /> {t('controls')}
      </NavLink>
    </>
  );

  return (
    <div className="arcade-shell flex min-h-screen flex-col bg-slate-950 font-sans text-slate-100 selection:bg-amber-400 selection:text-slate-950">
      <a
        href="#main-content"
        className="sr-only z-[100] rounded-lg bg-amber-400 px-4 py-2 font-semibold text-slate-950 focus:not-sr-only focus:absolute focus:left-4 focus:top-4 focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-white"
      >
        {t('skipToContent')}
      </a>
      <header className="arcade-topbar sticky top-0 z-50 border-b border-slate-800/80 bg-slate-950 px-4 sm:px-6">
        <div className="mx-auto flex min-h-[72px] max-w-7xl items-center justify-between gap-4">
          <Link
            to="/"
            className="group flex min-w-0 items-center gap-3"
            aria-label="PortalByte home"
          >
            <img
              src={`${import.meta.env.BASE_URL}brand/${horizontalLogo}`}
              alt=""
              aria-hidden="true"
              width="250"
              height="65"
              className="hidden h-[58px] w-auto max-w-[min(250px,32vw)] shrink-0 object-contain sm:block"
            />
            <img
              src={`${import.meta.env.BASE_URL}icons/favicon.svg`}
              alt=""
              aria-hidden="true"
              width="44"
              height="44"
              className="h-10 w-10 shrink-0 object-contain sm:hidden"
            />
          </Link>

          <nav
            className="hidden items-center gap-1 rounded-2xl border border-slate-800/80 bg-slate-900/50 p-1 md:flex"
            aria-label={t('mainNavigation')}
          >
            {navigation}
          </nav>

          <div className="hidden items-center gap-3 md:flex">
            <div
              className="inline-flex items-center gap-0.5 rounded-xl border border-line bg-surface p-1"
              role="group"
              aria-label={t('theme')}
            >
              <button
                id="theme-preference-system"
                type="button"
                onClick={() => setTheme('system')}
                aria-label={t('systemTheme')}
                aria-pressed={theme === 'system'}
                title={t('systemTheme')}
                className={`rounded-lg p-2 transition-colors focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-amber-400 ${theme === 'system' ? 'bg-amber-400/15 text-amber-500 shadow-sm' : 'text-muted hover:bg-amber-400/10 hover:text-amber-500'}`}
              >
                <Monitor className="h-4 w-4" />
              </button>
              <button
                id="theme-preference-light"
                type="button"
                onClick={() => setTheme('light')}
                aria-label={t('lightTheme')}
                aria-pressed={theme === 'light'}
                title={t('lightTheme')}
                className={`rounded-lg p-2 transition-colors focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-amber-400 ${theme === 'light' ? 'bg-amber-400/15 text-amber-500 shadow-sm' : 'text-muted hover:bg-amber-400/10 hover:text-amber-500'}`}
              >
                <Sun className="h-4 w-4" />
              </button>
              <button
                id="theme-preference-dark"
                type="button"
                onClick={() => setTheme('dark')}
                aria-label={t('darkTheme')}
                aria-pressed={theme === 'dark'}
                title={t('darkTheme')}
                className={`rounded-lg p-2 transition-colors focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-amber-400 ${theme === 'dark' ? 'bg-amber-400/15 text-amber-500 shadow-sm' : 'text-muted hover:bg-amber-400/10 hover:text-amber-500'}`}
              >
                <Moon className="h-4 w-4" />
              </button>
            </div>
            <label className="sr-only" htmlFor="language-preference">
              {t('language')}
            </label>
            <div className="inline-flex min-h-10 items-center gap-2 rounded-xl border border-line bg-surface px-3 transition-colors focus-within:ring-2 focus-within:ring-amber-400">
              <Languages className="h-4 w-4 shrink-0 text-muted" aria-hidden="true" />
              <select
                id="language-preference"
                value={language}
                onChange={(event) => setLanguage(event.target.value as typeof language)}
                aria-label={t('language')}
                className="w-8 cursor-pointer appearance-none bg-transparent py-1 text-xs font-semibold text-muted outline-none"
              >
                <option value="en">EN</option>
                <option value="fr">FR</option>
              </select>
              <ChevronDown className="h-3.5 w-3.5 shrink-0 text-muted" aria-hidden="true" />
            </div>
            <a
              href="https://github.com/Vorpalin/emulators-collection"
              target="_blank"
              rel="noopener noreferrer"
              aria-label={t('github')}
              className="rounded-lg p-2 text-slate-400 transition hover:bg-slate-800 hover:text-white"
            >
              <GithubMark className="h-4 w-4" />
            </a>
            {guest && ACCOUNTS_ENABLED && (
              <Link
                to="/login"
                className="inline-flex items-center gap-2 rounded-xl border border-amber-400/30 bg-amber-400/10 px-3 py-2 text-xs font-semibold text-amber-300 transition hover:bg-amber-400/20"
              >
                <LogIn className="h-3.5 w-3.5" /> {t('signIn')}
              </Link>
            )}
            {!guest && (
              <>
                <div className="h-6 w-px bg-slate-800" />
                <div
                  className="max-w-[180px] truncate text-xs text-slate-400"
                  title={username ?? user?.email ?? undefined}
                >
                  {username ?? user?.email}
                </div>
                <button
                  type="button"
                  onClick={() => void signOut()}
                  className="inline-flex items-center gap-2 rounded-xl border border-slate-800 bg-slate-900 px-3 py-2 text-xs font-semibold text-slate-300 transition hover:border-rose-500/30 hover:bg-rose-500/10 hover:text-rose-300 focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-amber-400"
                >
                  <LogOut className="h-3.5 w-3.5" /> {t('signOut')}
                </button>
              </>
            )}
          </div>

          <button
            ref={menuButtonRef}
            type="button"
            className="rounded-xl border border-slate-800 bg-slate-900 p-2 text-slate-300 focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-amber-400 md:hidden"
            aria-label={mobileMenuOpen ? t('closeMenu') : t('openMenu')}
            aria-expanded={mobileMenuOpen}
            aria-controls="mobile-navigation"
            onClick={() => setMobileMenuOpen((open) => !open)}
          >
            {mobileMenuOpen ? <X className="h-5 w-5" /> : <Menu className="h-5 w-5" />}
          </button>
        </div>

        {mobileMenuOpen && (
          <div id="mobile-navigation" className="border-t border-slate-800 py-3 md:hidden">
            <nav className="flex flex-col gap-1" aria-label={t('mobileNavigation')}>
              {navigation}
              {guest && ACCOUNTS_ENABLED && (
                <Link
                  to="/login"
                  className={tabClass({ isActive: false })}
                  onClick={() => setMobileMenuOpen(false)}
                >
                  <LogIn className="h-4 w-4" /> {t('signIn')}
                </Link>
              )}
              <a
                href="https://github.com/Vorpalin/emulators-collection"
                target="_blank"
                rel="noopener noreferrer"
                className={tabClass({ isActive: false })}
                onClick={() => setMobileMenuOpen(false)}
              >
                <GithubMark className="h-4 w-4" /> {t('github')}
              </a>
            </nav>
            <div className="mt-3 flex items-center justify-between gap-3 border-t border-slate-800 pt-3">
              <div
                className="inline-flex items-center gap-0.5 rounded-xl border border-line bg-surface p-1"
                role="group"
                aria-label={t('theme')}
              >
                <button
                  id="mobile-theme-preference-system"
                  type="button"
                  onClick={() => setTheme('system')}
                  aria-label={t('systemTheme')}
                  aria-pressed={theme === 'system'}
                  title={t('systemTheme')}
                  className={`rounded-lg p-2 transition-colors focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-amber-400 ${theme === 'system' ? 'bg-amber-400/15 text-amber-500 shadow-sm' : 'text-muted hover:bg-amber-400/10 hover:text-amber-500'}`}
                >
                  <Monitor className="h-4 w-4" />
                </button>
                <button
                  id="mobile-theme-preference-light"
                  type="button"
                  onClick={() => setTheme('light')}
                  aria-label={t('lightTheme')}
                  aria-pressed={theme === 'light'}
                  title={t('lightTheme')}
                  className={`rounded-lg p-2 transition-colors focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-amber-400 ${theme === 'light' ? 'bg-amber-400/15 text-amber-500 shadow-sm' : 'text-muted hover:bg-amber-400/10 hover:text-amber-500'}`}
                >
                  <Sun className="h-4 w-4" />
                </button>
                <button
                  id="mobile-theme-preference-dark"
                  type="button"
                  onClick={() => setTheme('dark')}
                  aria-label={t('darkTheme')}
                  aria-pressed={theme === 'dark'}
                  title={t('darkTheme')}
                  className={`rounded-lg p-2 transition-colors focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-amber-400 ${theme === 'dark' ? 'bg-amber-400/15 text-amber-500 shadow-sm' : 'text-muted hover:bg-amber-400/10 hover:text-amber-500'}`}
                >
                  <Moon className="h-4 w-4" />
                </button>
              </div>
              <label className="sr-only" htmlFor="mobile-language-preference">
                {t('language')}
              </label>
              <div className="inline-flex min-h-10 items-center gap-2 rounded-xl border border-line bg-surface px-3 focus-within:ring-2 focus-within:ring-amber-400">
                <Languages className="h-4 w-4 shrink-0 text-muted" aria-hidden="true" />
                <select
                  id="mobile-language-preference"
                  value={language}
                  onChange={(event) => setLanguage(event.target.value as typeof language)}
                  aria-label={t('language')}
                  className="w-[4.25rem] cursor-pointer appearance-none bg-transparent py-1 text-xs font-semibold text-muted outline-none"
                >
                  <option value="en">EN</option>
                  <option value="fr">FR</option>
                </select>
                <ChevronDown className="h-3.5 w-3.5 shrink-0 text-muted" aria-hidden="true" />
              </div>
              {!guest && (
                <>
                  <span className="max-w-[70%] truncate text-xs text-slate-400">
                    {username ?? user?.email}
                  </span>
                  <button
                    type="button"
                    onClick={() => void signOut()}
                    className="inline-flex items-center gap-2 rounded-lg px-3 py-2 text-xs text-slate-400 hover:bg-rose-500/10 hover:text-rose-300"
                  >
                    <LogOut className="h-3.5 w-3.5" /> {t('signOut')}
                  </button>
                </>
              )}
            </div>
          </div>
        )}
      </header>

      <main
        id="main-content"
        tabIndex={-1}
        className="mx-auto w-full max-w-7xl flex-1 px-4 py-6 outline-none sm:px-6 sm:py-8"
      >
        <Outlet />
      </main>

      <footer className="border-t border-slate-800/70 bg-slate-950 px-4 py-5 sm:px-6">
        <div className="mx-auto flex max-w-7xl flex-col items-center justify-between gap-2 text-xs text-slate-400 sm:flex-row">
          <span>© {new Date().getFullYear()} PortalByte</span>
          <span className="text-center text-[11px] text-slate-500">{t('localStorageNotice')}</span>
          <span className="flex items-center gap-1.5">
            {t('builtForRetro')} <ChevronRight className="h-3 w-3 text-teal-400" /> React ·
            WebAssembly
          </span>
        </div>
      </footer>
    </div>
  );
}
