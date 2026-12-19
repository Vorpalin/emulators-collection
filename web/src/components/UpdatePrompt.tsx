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
        className="ec-notice pointer-events-auto flex w-full max-w-sm items-center gap-3 px-4 py-3 text-sm"
      >
        <span className="flex-1">{needRefresh ? t('newVersion') : t('offlineReady')}</span>

        {needRefresh && (
          <button
            type="button"
            onClick={() => void updateServiceWorker(true)}
            className="ec-button-primary min-h-9 px-3 py-1.5 text-xs"
          >
            {t('reload')}
          </button>
        )}

        <button
          type="button"
          onClick={close}
          className="ec-icon-button min-h-9 px-2 py-1.5 text-xs"
          aria-label={t('dismissNotice')}
        >
          {needRefresh ? t('later') : t('ok')}
        </button>
      </div>
    </div>
  );
}
