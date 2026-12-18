import { useEffect, useRef } from 'react';
import { useRegisterSW } from 'virtual:pwa-register/react';
import { useI18n } from '../i18n/I18nProvider';

const CHECK_EVERY_MS = 60 * 60 * 1000;

/**
 * Checks if the application is installed as a Progressive Web App (PWA).
 * @returns {boolean} True if the app is installed as a PWA, false otherwise.
 */
function isInstalledPWA(): boolean {
  return (
    window.matchMedia('(display-mode: standalone)').matches ||
    ('standalone' in navigator &&
      (navigator as Navigator & { standalone?: boolean }).standalone === true)
  );
}

/**
 * UpdatePrompt component displays a prompt to the user when a new version of the app is available or when the app is ready to work offline.
 * @returns {JSX.Element | null} The rendered UpdatePrompt component or null if no prompt is needed.
 */
export default function UpdatePrompt() {
  const { t } = useI18n();
  const updateInterval = useRef<number | null>(null);

  useEffect(() => {
    return () => {
      if (updateInterval.current !== null) {
        window.clearInterval(updateInterval.current);
        updateInterval.current = null;
      }
    };
  }, []);
  const {
    needRefresh: [needRefresh, setNeedRefresh],
    offlineReady: [offlineReady, setOfflineReady],
    updateServiceWorker,
  } = useRegisterSW({
    onRegisteredSW(_url, registration) {
      if (registration) {
        if (updateInterval.current !== null) {
          window.clearInterval(updateInterval.current);
        }
        updateInterval.current = window.setInterval(
          () => void registration.update(),
          CHECK_EVERY_MS,
        );
      }
    },
  });

  const installedPWA = isInstalledPWA();

  if (!needRefresh && !(offlineReady && installedPWA)) {
    return null;
  }

  const close = () => {
    setNeedRefresh(false);
    setOfflineReady(false);
  };

  return (
    <div
      className="fixed inset-x-0 bottom-0 z-50 flex justify-center px-4 pointer-events-none"
      style={{
        paddingBottom: 'calc(env(safe-area-inset-bottom, 0px) + 1rem)',
      }}
    >
      <div
        role="status"
        className="pointer-events-auto flex items-center gap-3 bg-slate-900 border border-slate-700 text-slate-200 text-sm rounded-xl shadow-2xl px-4 py-3 max-w-sm w-full"
      >
        <span className="flex-1">{needRefresh ? t('newVersion') : t('offlineReady')}</span>

        {needRefresh && (
          <button
            type="button"
            onClick={() => void updateServiceWorker(true)}
            className="bg-amber-400 hover:bg-amber-300 text-slate-950 font-semibold px-3 py-1.5 rounded-lg transition"
          >
            {t('reload')}
          </button>
        )}

        <button
          type="button"
          onClick={close}
          className="text-slate-400 hover:text-slate-200 px-2 py-1.5 rounded-lg transition"
          aria-label={t('dismissNotice')}
        >
          {needRefresh ? t('later') : t('ok')}
        </button>
      </div>
    </div>
  );
}
