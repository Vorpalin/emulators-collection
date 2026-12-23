import { useEffect, useState, type RefObject } from 'react';
import { useI18n } from '../../i18n/I18nProvider';

/** Tracks and toggles fullscreen mode for one element. */
export function useFullscreen(
  frameRef: RefObject<HTMLElement | null>,
  setError: (error: string | null) => void,
) {
  const { t } = useI18n();
  const [fullscreen, setFullscreen] = useState(false);

  useEffect(() => {
    const onChange = () => setFullscreen(document.fullscreenElement === frameRef.current);

    document.addEventListener('fullscreenchange', onChange);
    return () => document.removeEventListener('fullscreenchange', onChange);
  }, [frameRef]);

  const toggleFullscreen = async () => {
    try {
      if (document.fullscreenElement) {
        await document.exitFullscreen();
      } else {
        await frameRef.current?.requestFullscreen();
      }
    } catch (e) {
      setError(e instanceof Error ? e.message : t('unableFullscreen'));
    }
  };

  return { fullscreen, toggleFullscreen };
}
