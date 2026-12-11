import { useEffect } from 'react';

/**
 * Keeps the screen awake while `active` is true (e.g. during gameplay on a phone, where the
 * display would otherwise dim after a few seconds without touch input).
 *
 * The browser releases a wake lock whenever the tab is hidden, so it is requested again when
 * the page becomes visible. Browsers without the Screen Wake Lock API, or that deny the
 * request (battery saver, for instance), are silently left alone: the screen just dims as usual.
 * @param active - Whether the screen should be kept awake.
 */
export function useWakeLock(active: boolean): void {
  useEffect(() => {
    if (!active || !('wakeLock' in navigator)) return;

    let sentinel: WakeLockSentinel | null = null;
    let cancelled = false;

    const request = async () => {
      try {
        const lock = await navigator.wakeLock.request('screen');
        if (cancelled) {
          void lock.release();
          return;
        }
        sentinel = lock;
      } catch {
        // Denied or unsupported right now: nothing to do.
      }
    };

    const onVisibilityChange = () => {
      if (document.visibilityState === 'visible' && (!sentinel || sentinel.released)) {
        void request();
      }
    };

    void request();
    document.addEventListener('visibilitychange', onVisibilityChange);

    return () => {
      cancelled = true;
      document.removeEventListener('visibilitychange', onVisibilityChange);
      void sentinel?.release();
    };
  }, [active]);
}
