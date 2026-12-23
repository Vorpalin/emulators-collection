import { useRef, type ChangeEvent, type RefObject } from 'react';
import { restoreSaveState } from '../../lib/restoreSaveState';
import type { EmulatorSession } from '../../emulator/session';
import { useI18n } from '../../i18n/I18nProvider';
import type { Game } from '../../types';

interface Options {
  game: Game | null;
  sessionRef: RefObject<EmulatorSession | null>;
  setPaused: (paused: boolean) => void;
  setBusy: (busy: boolean) => void;
  setError: (error: string | null) => void;
  setMessage: (message: string | null) => void;
}

/** Downloads and loads save states as files. */
export function useStateFiles({
  game,
  sessionRef,
  setPaused,
  setBusy: setStateLoading,
  setError,
  setMessage: setStateMessage,
}: Options) {
  const { t } = useI18n();
  const stateInputRef = useRef<HTMLInputElement>(null);

  const sanitizeFilename = (name: string) =>
    name
      .replace(/[<>:"/\\|?*]/g, '_')
      .replace(/\s+/g, '_')
      .slice(0, 100);

  const saveState = () => {
    const session = sessionRef.current;

    if (!session || !game) return;

    setError(null);
    setStateMessage(null);

    try {
      const state = session.saveState();

      const blob = new Blob([state], {
        type: 'application/json',
      });

      const url = URL.createObjectURL(blob);
      const anchor = document.createElement('a');

      anchor.href = url;
      anchor.download = `${sanitizeFilename(game.title)}.state.json`;
      document.body.appendChild(anchor);
      anchor.click();
      anchor.remove();

      URL.revokeObjectURL(url);
      setStateMessage(t('saveStateDownloaded'));
    } catch (e) {
      setError(e instanceof Error ? e.message : String(e));
    }
  };

  const openStatePicker = () => {
    if (!sessionRef.current) return;

    stateInputRef.current?.click();
  };

  const loadState = async (event: ChangeEvent<HTMLInputElement>) => {
    const file = event.target.files?.[0];
    const session = sessionRef.current;

    event.target.value = '';

    if (!file || !session) return;

    setStateLoading(true);
    setError(null);
    setStateMessage(null);

    try {
      const data = await file.text();

      const success = restoreSaveState(session, data);

      if (!success) {
        throw new Error(t('saveStateLoadFailed'));
      }

      setPaused(session.isPaused);
      setStateMessage(t('saveStateLoaded'));
    } catch (e) {
      setError(e instanceof Error ? e.message : String(e));
    } finally {
      setPaused(session.isPaused);
      setStateLoading(false);
    }
  };

  return { stateInputRef, saveState, openStatePicker, loadState };
}
