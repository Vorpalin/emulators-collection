import { useEffect, useRef, useState, type RefObject } from 'react';
import { useWakeLock } from '../useWakeLock';
import { loadBattery, saveBattery } from '../../lib/batteryStore';
import { EmulatorSession } from '../../emulator/session';
import { SYSTEMS } from '../../emulator/systems';
import { useI18n } from '../../i18n/I18nProvider';
import type { useSettings } from '../useSettings';
import type { useGameLoader } from './useGameLoader';

type Settings = ReturnType<typeof useSettings>;

type Options = ReturnType<typeof useGameLoader> & {
  gameId: string | undefined;
  canvasRef: RefObject<HTMLCanvasElement | null>;
  /** Optional native-display canvases, indexed by display ID. */
  canvases?: RefObject<HTMLCanvasElement | null>[];
  bindingsFor: Settings['bindingsFor'];
  defaultVolume: number;
};

/** Owns the emulator session: startup, teardown and playback controls. */
export function useEmulatorSession({
  gameId,
  game,
  rom,
  status,
  setStatus,
  setError,
  canvasRef,
  canvases,
  bindingsFor,
  defaultVolume,
}: Options) {
  const { t } = useI18n();
  const [paused, setPaused] = useState(false);
  const [fastForward, setFastForward] = useState(false);
  const [muted, setMuted] = useState(false);
  const [volume, setVolume] = useState<number | null>(null);
  const sessionRef = useRef<EmulatorSession | null>(null);
  const startRequestRef = useRef(0);
  const effectiveVolume = volume ?? defaultVolume;
  const playing = status === 'playing';

  useEffect(
    () => () => {
      startRequestRef.current++;
      sessionRef.current?.destroy();
      sessionRef.current = null;
    },
    [gameId],
  );

  const start = async () => {
    if (!game || !rom || !canvasRef.current) return;
    const requestId = ++startRequestRef.current;

    const system = SYSTEMS[game.system];
    if (!system) {
      setError(t('unsupportedSystem', { system: String(game.system ?? 'unknown') }));
      setStatus('error');
      return;
    }

    // Restore the in-game save, if any. If browser storage is unavailable the
    // game still plays, it just cannot keep its save.
    let battery: Uint8Array | null = null;

    try {
      battery = await loadBattery(game.id);
    } catch (e) {
      console.warn('Unable to read the stored in-game save:', e);
    }

    if (requestId !== startRequestRef.current) return;

    const session = new EmulatorSession({
      canvas: canvasRef.current,
      canvases: canvases?.map((canvasRef) => canvasRef.current ?? undefined),
      system,
      bindings: bindingsFor(game.system),
      volume: effectiveVolume,
      onBatterySave: (data) => {
        // Silent on success; only tell the player if the save could not be stored.
        saveBattery(game.id, data).catch(() => setError(t('gameSaveFailed')));
      },
    });

    sessionRef.current = session;
    try {
      await session.start(rom, battery);
      // Navigation or a game change may destroy the session while audio/WASM
      // initialization is awaiting browser APIs. Do not publish a dead session.
      if (
        requestId !== startRequestRef.current ||
        session.isDestroyed ||
        sessionRef.current !== session
      )
        return;
      setPaused(false);
      setFastForward(false);
      setStatus('playing');
    } catch (e) {
      session.destroy();
      if (sessionRef.current === session) sessionRef.current = null;
      setError(e instanceof Error ? e.message : String(e));
      setStatus('error');
    }
  };

  useWakeLock(playing && !paused);

  // Pause automatically when the tab is hidden: no point burning CPU and battery in the
  // background. The game stays paused on return so the player resumes on purpose.
  useEffect(() => {
    if (status !== 'playing') return;

    const onVisibilityChange = () => {
      const s = sessionRef.current;
      if (document.visibilityState === 'hidden' && s && !s.isPaused) {
        s.pause();
        setPaused(true);
      }
    };

    document.addEventListener('visibilitychange', onVisibilityChange);
    return () => document.removeEventListener('visibilitychange', onVisibilityChange);
  }, [status]);

  const togglePause = () => {
    const s = sessionRef.current;
    if (!s) return;

    if (s.isPaused) {
      s.resume();
    } else {
      s.pause();
    }

    setPaused(s.isPaused);
  };

  const toggleFastForward = () => {
    const next = !fastForward;
    setFastForward(next);
    sessionRef.current?.setFastForward(next);
  };

  const toggleMute = () => {
    const next = !muted;

    setMuted(next);
    sessionRef.current?.setMuted(next);
  };

  const onVolume = (v: number) => {
    setVolume(v);
    setMuted(false);

    sessionRef.current?.setMuted(false);
    sessionRef.current?.setVolume(v);
  };

  const reset = () => sessionRef.current?.reset();

  const pressAction = (actionId: string, pressed: boolean) =>
    sessionRef.current?.setActionPressed(actionId, pressed);

  return {
    sessionRef,
    paused,
    setPaused,
    fastForward,
    muted,
    effectiveVolume,
    start,
    reset,
    pressAction,
    togglePause,
    toggleFastForward,
    toggleMute,
    onVolume,
  };
}
