import { useCallback, useEffect, useRef, useState } from 'react';
import { useScreenGlow } from '../hooks/useScreenGlow';
import { useDisplaySettings } from '../hooks/useDisplaySettings';
import { useIntegerScaleCanvas } from '../hooks/useIntegerScaleCanvas';
import { useSaveSlots } from '../hooks/useSaveSlots';
import { Link, useParams } from 'react-router-dom';
import {
  AlertCircle,
  ArrowLeft,
  Download,
  FolderOpen,
  FastForward,
  Gamepad2,
  Maximize2,
  Minimize2,
  Pause,
  Play,
  Plus,
  RotateCcw,
  Save,
  Trash2,
  SlidersHorizontal,
  Upload,
  Volume2,
  VolumeX,
} from 'lucide-react';
import { loadLocalGame, loadRom } from '../hooks/useGames';
import { loadBattery, saveBattery } from '../lib/batteryStore';
import { restoreSaveState } from '../lib/restoreSaveState';
import { useSettings } from '../hooks/useSettings';
import { useAuth } from '../auth/AuthProvider';
import { useWakeLock } from '../hooks/useWakeLock';
import ControllerLayout from '../components/ControllerLayout';
import DisplayPanel from '../components/DisplayPanel';
import { useKeyLabel } from '../emulator/keyboardLayout';
import TouchControls, {
  COMPACT_LANDSCAPE_QUERY,
  useIsTouchDevice,
  useMediaQuery,
} from '../components/TouchControls';
import { useGamepadName } from '../emulator/gamepad';
import { EmulatorSession } from '../emulator/session';
import { BrowserRuntimeConnection } from '../emulator/browserRuntimeConnection';
import { SYSTEMS } from '../emulator/systems';
import type { ControlLease } from '../emulator/protocol';
import type { Game } from '../types';
import { useI18n } from '../i18n/I18nProvider';

type Status = 'loading' | 'ready' | 'playing' | 'error';

/**
 * PlayerPage component is responsible for rendering the game player interface. It manages the state of the game, including loading the ROM, handling user input, and controlling the emulator session. The component provides controls for pausing, muting, saving/loading states, and adjusting volume.
 * @returns A React component that renders the player page for playing games in the emulator.
 */
export default function PlayerPage() {
  const { gameId } = useParams();
  const { settings, loading: settingsLoading, update, bindingsFor } = useSettings();
  const { guest } = useAuth();
  const isTouch = useIsTouchDevice();
  const isLandscape = useMediaQuery('(orientation: landscape)');
  const compactLandscape = useMediaQuery(COMPACT_LANDSCAPE_QUERY);
  // A phone held sideways has very little vertical space: the player then takes
  // over the whole viewport (no site header / footer) so the screen, the touch
  // controls and the control bar are all visible at once without scrolling.
  const immersive = isTouch && compactLandscape;
  const gamepad = useGamepadName();
  const { t } = useI18n();
  const keyLabel = useKeyLabel();

  const [game, setGame] = useState<Game | null>(null);
  const [rom, setRom] = useState<Uint8Array | null>(null);
  const [status, setStatus] = useState<Status>('loading');
  const [error, setError] = useState<string | null>(null);

  // Game Boy Color games (cartridge header flag 0x80/0xC0 at 0x143) render in
  // real colours, so the monochrome Game Boy palettes do not apply to them.
  const isColorGameBoy =
    game?.system === 'gameboy' && !!rom && (rom[0x143] === 0x80 || rom[0x143] === 0xc0);
  const gbPalette = isColorGameBoy ? 'native' : undefined;

  const [paused, setPaused] = useState(false);
  const [fastForward, setFastForward] = useState(false);
  const [muted, setMuted] = useState(false);
  const [volume, setVolume] = useState<number | null>(null);
  const [stateLoading, setStateLoading] = useState(false);
  const [stateMessage, setStateMessage] = useState<string | null>(null);
  const saveDialogRef = useRef<HTMLDialogElement>(null);
  const [fullscreen, setFullscreen] = useState(false);
  const [desktopControllerOpen, setDesktopControllerOpen] = useState(false);
  const [desktopPressedActions, setDesktopPressedActions] = useState<string[]>([]);
  const [desktopKeyboardActions, setDesktopKeyboardActions] = useState<string[]>([]);
  const desktopPhysicalKeysRef = useRef<Set<string>>(new Set());

  const canvasRef = useRef<HTMLCanvasElement>(null);
  const [canvas, setCanvas] = useState<HTMLCanvasElement | null>(null);
  const setCanvasRef = useCallback((node: HTMLCanvasElement | null) => {
    canvasRef.current = node;
    setCanvas(node);
  }, []);
  const frameRef = useRef<HTMLDivElement>(null);
  const sessionRef = useRef<EmulatorSession | null>(null);
  const runtimeConnectionRef = useRef<BrowserRuntimeConnection | null>(null);
  const [runtimeEnabled, setRuntimeEnabled] = useState(false);
  const [runtimeConnecting, setRuntimeConnecting] = useState(false);
  const [agentLease, setAgentLease] = useState<ControlLease | null>(null);
  const [revokingLease, setRevokingLease] = useState(false);
  const [runtimeSessionId, setRuntimeSessionId] = useState<string | null>(null);
  const [sessionIdCopied, setSessionIdCopied] = useState(false);
  const startRequestRef = useRef(0);
  const stateInputRef = useRef<HTMLInputElement>(null);

  const { display, setDisplay } = useDisplaySettings(game?.system);
  const [displayOptionsOpen, setDisplayOptionsOpen] = useState(false);
  const glowColor = useScreenGlow(canvas, display.glow, status === 'playing');

  useIntegerScaleCanvas(canvas, display.integerScale);

  const effectiveVolume = volume ?? settings.volume;

  useEffect(() => {
    let cancelled = false;
    setError(null);
    setGame(null);
    setRom(null);
    setRuntimeEnabled(false);
    setRuntimeConnecting(false);
    setStatus('loading');

    (async () => {
      try {
        if (!gameId) throw new Error('Missing game identifier.');

        const g = await loadLocalGame(gameId);
        if (!g) {
          throw new Error(
            'This game is not part of this browser library. Import its ROM in this browser to play it.',
          );
        }

        const bytes = await loadRom(g);

        if (cancelled) return;

        setGame(g);
        setRom(bytes);
        setStatus('ready');
      } catch (e) {
        if (cancelled) return;

        setError(e instanceof Error ? e.message : String(e));
        setStatus('error');
      }
    })();

    return () => {
      cancelled = true;
    };
  }, [gameId]);

  useEffect(
    () => () => {
      startRequestRef.current++;
      void runtimeConnectionRef.current?.close();
      runtimeConnectionRef.current = null;
      sessionRef.current?.destroy();
      sessionRef.current = null;
    },
    [gameId],
  );

  useEffect(() => {
    const onChange = () => setFullscreen(document.fullscreenElement === frameRef.current);

    document.addEventListener('fullscreenchange', onChange);
    return () => document.removeEventListener('fullscreenchange', onChange);
  }, []);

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

  const saveSlotActions = useSaveSlots({
    gameId: game?.id,
    getState: () => sessionRef.current?.saveState() ?? null,
    restoreState: (data) => {
      const session = sessionRef.current;
      return !!session && restoreSaveState(session, data);
    },
    onStateRestored: () => {
      if (sessionRef.current) setPaused(sessionRef.current.isPaused);
    },
    setBusy: setStateLoading,
    setError,
    setMessage: setStateMessage,
    messages: {
      saveSlotSaved: t('saveSlotSaved'),
      loadSlotLoaded: t('loadSlotLoaded'),
      deleteSlotDone: t('deleteSlotDone'),
      saveStateLoadFailed: t('saveStateLoadFailed'),
    },
  });
  const {
    saveSlots,
    selectedSaveSlot,
    setSelectedSaveSlot,
    saveDialog,
    setSaveDialog,
    newSlotName,
    setNewSlotName,
    saveToSlot,
    createSaveSlot,
    loadFromSlot,
    removeSaveSlot,
  } = saveSlotActions;

  useEffect(() => {
    const dialog = saveDialogRef.current;
    if (!dialog) return;
    if (saveDialog && !dialog.open) dialog.showModal();
    if (!saveDialog && dialog.open) dialog.close();
  }, [saveDialog]);

  useWakeLock(status === 'playing' && !paused);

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

  const toggleRuntimeAccess = async () => {
    const current = runtimeConnectionRef.current;
    if (current) {
      runtimeConnectionRef.current = null;
      setRuntimeEnabled(false);
      setRuntimeConnecting(false);
      setAgentLease(null);
      setRuntimeSessionId(null);
      await current.close();
      return;
    }
    if (!game || !sessionRef.current || !playing) return;

    const activeSession = sessionRef.current;
    const activeSystem = SYSTEMS[game.system];
    if (!activeSystem) return;

    const connection = new BrowserRuntimeConnection({
      session: activeSession,
      systemId: game.system,
      actions: new Set(activeSystem.actions.map((action) => action.id)),
      onStateChange: (state) => {
        if (runtimeConnectionRef.current !== connection) return;
        setRuntimeEnabled(state === 'connected');
        if (state === 'connected') setRuntimeSessionId(connection.currentSessionId);
        if (state === 'disconnected') {
          setRuntimeConnecting(false);
          setAgentLease(null);
          setRuntimeSessionId(null);
          runtimeConnectionRef.current = null;
        }
      },
      onLeaseChange: (lease) => {
        if (runtimeConnectionRef.current === connection) setAgentLease(lease);
      },
      onError: (runtimeError) => {
        if (runtimeConnectionRef.current === connection) {
          setError(runtimeError.message);
        }
      },
    });

    runtimeConnectionRef.current = connection;
    setRuntimeConnecting(true);
    setStateMessage(null);
    try {
      await connection.connect();
      if (runtimeConnectionRef.current === connection) setRuntimeEnabled(true);
    } catch (runtimeError) {
      if (runtimeConnectionRef.current === connection) {
        runtimeConnectionRef.current = null;
        setRuntimeEnabled(false);
        setError(runtimeError instanceof Error ? runtimeError.message : String(runtimeError));
      }
    } finally {
      if (runtimeConnectionRef.current === connection) setRuntimeConnecting(false);
    }
  };

  const copySessionId = async () => {
    if (!runtimeSessionId) return;
    try {
      await navigator.clipboard.writeText(runtimeSessionId);
      setSessionIdCopied(true);
      window.setTimeout(() => setSessionIdCopied(false), 2000);
    } catch {
      // Clipboard access can be denied; the ID stays visible and selectable.
    }
  };

  const revokeAgentControl = async () => {
    const current = runtimeConnectionRef.current;
    if (!current || revokingLease) return;
    setRevokingLease(true);
    try {
      await current.revokeLease();
    } catch (revokeError) {
      setError(revokeError instanceof Error ? revokeError.message : String(revokeError));
    } finally {
      setRevokingLease(false);
    }
  };

  const pressAction = (actionId: string, pressed: boolean) =>
    sessionRef.current?.setActionPressed(actionId, pressed);

  useEffect(() => {
    if (status === 'playing' && !paused) return;
    setDesktopPressedActions([]);
    setDesktopKeyboardActions([]);
    desktopPhysicalKeysRef.current.clear();
  }, [status, paused, gameId]);

  // Mirror physical keyboard input in the on-screen controller. The emulator
  // session handles the actual game input; this effect only drives the UI.
  useEffect(() => {
    if (!desktopControllerOpen || isTouch || status !== 'playing' || paused || !game) {
      desktopPhysicalKeysRef.current.clear();
      setDesktopKeyboardActions([]);
      return;
    }

    const systemId = game.system;
    const bindings = bindingsFor(systemId);
    const updateActiveActions = () => {
      const pressedKeys = desktopPhysicalKeysRef.current;
      const active = Object.entries(bindings)
        .filter(([, keys]) => keys.some((code) => pressedKeys.has(code)))
        .map(([actionId]) => actionId);
      setDesktopKeyboardActions((current) =>
        current.length === active.length &&
        current.every((action, index) => action === active[index])
          ? current
          : active,
      );
    };

    const onKeyDown = (event: KeyboardEvent) => {
      if (event.code === '' || event.repeat) return;
      if (
        event.target instanceof Element &&
        event.target.closest('input, select, textarea, button, [contenteditable="true"]')
      ) {
        return;
      }
      desktopPhysicalKeysRef.current.add(event.code);
      updateActiveActions();
    };

    const onKeyUp = (event: KeyboardEvent) => {
      desktopPhysicalKeysRef.current.delete(event.code);
      updateActiveActions();
    };

    const releasePhysicalKeys = () => {
      desktopPhysicalKeysRef.current.clear();
      setDesktopKeyboardActions([]);
    };

    window.addEventListener('keydown', onKeyDown);
    window.addEventListener('keyup', onKeyUp);
    window.addEventListener('blur', releasePhysicalKeys);
    document.addEventListener('visibilitychange', releasePhysicalKeys);

    return () => {
      window.removeEventListener('keydown', onKeyDown);
      window.removeEventListener('keyup', onKeyUp);
      window.removeEventListener('blur', releasePhysicalKeys);
      document.removeEventListener('visibilitychange', releasePhysicalKeys);
      releasePhysicalKeys();
    };
  }, [status, paused, game?.system, game, desktopControllerOpen, isTouch, bindingsFor]);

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

  const loadState = async (event: React.ChangeEvent<HTMLInputElement>) => {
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

  if (status === 'error') {
    return (
      <div className="mx-auto mt-12 max-w-xl space-y-4">
        <div
          role="alert"
          className="ec-notice ec-notice--error flex items-start space-x-3 p-4 text-sm"
        >
          <AlertCircle className="w-5 h-5 shrink-0 mt-0.5" />
          <span>{error}</span>
        </div>

        <Link to="/" className="text-sm text-amber-400 hover:underline">
          ← {t('returnLibrary')}
        </Link>
      </div>
    );
  }

  const system = game ? SYSTEMS[game.system] : null;
  const nativeAspect = system?.displayAspect ?? 1;
  const aspect =
    system?.aspectRatios?.find((option) => option.value === display.ratio)?.aspect ?? nativeAspect;
  const playing = status === 'playing';

  // Width of the game screen. It is bounded by the available *height* so the
  // whole screen stays visible: in the immersive (landscape phone) layout the
  // title bar and the control bar are subtracted from the dynamic viewport.
  const screenWidth = immersive
    ? `min(100%, calc((100dvh - 6rem) * ${aspect}))`
    : `min(100%, calc(${isLandscape && isTouch ? 52 : 65}dvh * ${aspect}))`;

  const bar = `ec-player-control ${immersive ? 'min-h-9 min-w-9 p-1.5' : 'p-2'}`;

  // On touch devices the display options open as an overlay on top of the
  // screen area (scrollable, never taller than that area) so they do not push
  // the controls out of the viewport. On desktop they stay in the page flow.
  const displayPanel = (
    <DisplayPanel
      open={displayOptionsOpen}
      display={display}
      setDisplay={setDisplay}
      system={system}
      isTouch={isTouch}
      isColorGameBoy={isColorGameBoy}
      onClose={() => setDisplayOptionsOpen(false)}
    />
  );

  return (
    <div className="space-y-4">
      {!immersive && (
        <Link
          to="/"
          className="inline-flex items-center space-x-1.5 text-sm text-slate-400 hover:text-amber-400"
        >
          <ArrowLeft className="w-4 h-4" />
          <span>{t('library')}</span>
        </Link>
      )}

      <div
        ref={frameRef}
        data-arcade-system={game?.system}
        aria-busy={status === 'loading' || settingsLoading}
        style={
          immersive
            ? {
                paddingLeft: 'env(safe-area-inset-left)',
                paddingRight: 'env(safe-area-inset-right)',
                paddingBottom: 'env(safe-area-inset-bottom)',
              }
            : undefined
        }
        className={
          'arcade-player flex flex-col overflow-hidden bg-slate-950 shadow-2xl ' +
          (immersive
            ? 'fixed inset-0 z-[60] rounded-none'
            : 'relative rounded-2xl border border-slate-800')
        }
      >
        {/* Title bar */}
        <div
          className={`bg-slate-900/90 border-b border-slate-800 flex items-center justify-between ${
            immersive ? 'px-3 py-1.5' : 'px-4 py-2.5'
          }`}
        >
          <div className="flex items-center space-x-3 min-w-0">
            {immersive && (
              <Link
                to="/"
                aria-label={t('returnLibrary')}
                title={t('returnLibrary')}
                className="shrink-0 rounded-lg p-1 text-slate-400 transition hover:text-amber-400"
              >
                <ArrowLeft className="w-4 h-4" />
              </Link>
            )}

            <span
              className={`shrink-0 w-2.5 h-2.5 rounded-full ${
                playing && !paused ? 'bg-emerald-500 animate-pulse' : 'bg-slate-600'
              }`}
            />

            <span className="font-bold text-sm text-slate-200 truncate">
              {game?.title ?? t('loading')}
            </span>

            {system && (
              <span className="shrink-0 bg-slate-800 text-slate-400 text-xs px-2 py-0.5 rounded font-mono">
                {system.label}
              </span>
            )}

            {gamepad && (
              <span
                className="flex shrink-0 items-center space-x-1 text-xs text-emerald-400"
                title={gamepad}
              >
                <Gamepad2 className="w-3.5 h-3.5" />
                <span className="hidden sm:inline">{t('controller')}</span>
              </span>
            )}
          </div>
          {playing && !guest && (
            <button
              type="button"
              onClick={() => void toggleRuntimeAccess()}
              disabled={runtimeConnecting}
              aria-pressed={runtimeEnabled}
              className="ml-3 shrink-0 rounded-lg border border-slate-700 px-2.5 py-1.5 text-xs font-medium text-slate-200 transition hover:border-amber-500 hover:text-amber-300 disabled:cursor-wait disabled:opacity-60"
            >
              {runtimeConnecting
                ? t('runtimeConnecting')
                : runtimeEnabled
                  ? t('disableRuntimeAccess')
                  : t('enableRuntimeAccess')}
            </button>
          )}
        </div>

        {runtimeEnabled && runtimeSessionId && (
          <div className="flex items-center justify-between gap-3 border-b border-slate-800 bg-slate-900/60 px-4 py-2 text-xs text-slate-300">
            <span className="min-w-0">
              {t('mcpSessionId')}{' '}
              <code className="select-all break-all font-mono text-slate-100">
                {runtimeSessionId}
              </code>
            </span>
            <button
              type="button"
              onClick={() => void copySessionId()}
              className="shrink-0 rounded-md border border-slate-700 px-2 py-1 font-medium text-slate-200 transition hover:border-amber-500 hover:text-amber-300"
            >
              {sessionIdCopied ? t('sessionIdCopied') : t('copySessionId')}
            </button>
          </div>
        )}

        {runtimeEnabled && agentLease && (
          <div
            role="status"
            aria-live="polite"
            className="flex items-center justify-between gap-3 border-b border-amber-500/30 bg-amber-500/10 px-4 py-2 text-xs text-amber-200"
          >
            <span className="min-w-0 truncate">
              {t('agentControlActive')}
              <span className="ml-1 font-mono text-amber-300/70" title={agentLease.controller_id}>
                ({agentLease.controller_id.replace(/^mcp-client:/, '').slice(0, 8)})
              </span>
            </span>
            <button
              type="button"
              onClick={() => void revokeAgentControl()}
              disabled={revokingLease}
              className="shrink-0 rounded-md border border-amber-500/50 px-2 py-1 font-medium text-amber-100 transition hover:bg-amber-500/20 disabled:cursor-wait disabled:opacity-60"
            >
              {revokingLease ? t('agentControlRevoking') : t('revokeAgentControl')}
            </button>
          </div>
        )}

        {/* Game screen and optional desktop controller. On wide screens the
            controller sits beside the game instead of pushing it below. */}
        <div
          className={
            'relative ' +
            (immersive ? 'min-h-0 flex-1 ' : '') +
            (!isTouch && desktopControllerOpen && playing && !paused
              ? 'grid grid-cols-1 items-center gap-3 xl:grid-cols-[minmax(140px,180px)_minmax(0,1fr)_minmax(140px,180px)] xl:gap-4 xl:p-4'
              : '')
          }
        >
          <div className="min-w-0 xl:order-2">
            <TouchControls
              system={system}
              enabled={isTouch}
              disabled={!playing || paused}
              onAction={pressAction}
            >
              <div
                className={`arcade-screen relative flex items-center justify-center bg-black ${
                  immersive
                    ? 'p-1'
                    : `p-3 sm:p-4 ${
                        isLandscape && isTouch ? 'min-h-[160px]' : 'min-h-[240px] sm:min-h-[320px]'
                      }`
                }`}
              >
                <div
                  className={
                    'relative flex items-center justify-center overflow-hidden shadow-2xl ' +
                    (display.deviceFrame === 'gameboy'
                      ? immersive
                        ? 'border-[8px] border-[#8b956d] rounded-[18px]'
                        : 'border-[14px] border-[#8b956d] rounded-[28px]'
                      : display.deviceFrame === 'arcade'
                        ? immersive
                          ? 'border-[6px] border-slate-700 rounded-lg'
                          : 'border-[10px] border-slate-700 rounded-xl'
                        : 'border-4 border-slate-800 rounded-lg')
                  }
                  style={{
                    aspectRatio: String(aspect),
                    boxShadow:
                      display.glow && playing
                        ? `0 0 24px 4px ${glowColor}, 0 0 65px ${glowColor}`
                        : undefined,
                    width: screenWidth,
                  }}
                >
                  <canvas
                    ref={setCanvasRef}
                    role="img"
                    aria-label={t('gameScreen', { title: game?.title ?? t('game') })}
                    className={
                      'block ' +
                      (display.blur ? 'display-soft-blur ' : '') +
                      ((gbPalette ?? display.palette) === 'gb-green'
                        ? 'display-gb-green'
                        : (gbPalette ?? display.palette) === 'gb-gray'
                          ? 'display-gb-gray'
                          : (gbPalette ?? display.palette) === 'gb-blue'
                            ? 'display-gb-blue'
                            : '') +
                      (display.integerScale ? ' display-integer-scale' : ' display-smooth-scale')
                    }
                  />

                  {playing && (display.scanlines || display.curvature) && (
                    <div
                      className={
                        'pointer-events-none absolute inset-0 z-20 ' +
                        (display.curvature ? 'display-curvature' : '')
                      }
                      style={{
                        background: display.scanlines
                          ? 'linear-gradient(rgba(18,16,16,0) 50%, rgba(0,0,0,0.25) 50%), linear-gradient(90deg, rgba(255,0,0,0.06), rgba(0,255,0,0.02), rgba(0,0,255,0.06))'
                          : undefined,
                        backgroundSize: '100% 4px, 6px 100%',
                      }}
                    />
                  )}

                  {paused && (
                    <div className="absolute inset-0 bg-slate-950/70 flex flex-col items-center justify-center text-white z-30">
                      <Pause className="w-8 h-8 sm:w-12 sm:h-12 text-amber-400 mb-1 sm:mb-2" />
                      <span className="font-bold tracking-widest text-sm sm:text-lg">
                        {t('pause')}
                      </span>
                    </div>
                  )}

                  {!playing && (
                    <div className="absolute inset-0 z-30 bg-slate-950 flex items-center justify-center">
                      <button
                        type="button"
                        onClick={() => void start()}
                        disabled={status !== 'ready' || settingsLoading}
                        className={`ec-button-primary flex items-center space-x-2 rounded-xl font-bold shadow-lg ${
                          immersive ? 'px-4 py-2 text-sm' : 'px-6 py-3'
                        }`}
                      >
                        <Play className="w-5 h-5 fill-current" />
                        <span role="status" aria-live="polite">
                          {status === 'loading' || settingsLoading ? t('loading') : t('startGame')}
                        </span>
                      </button>
                    </div>
                  )}
                </div>
              </div>
            </TouchControls>
          </div>

          {!isTouch && desktopControllerOpen && playing && !paused && system && (
            <>
              {(['left', 'right'] as const).map((side) => (
                <div
                  key={side}
                  className={`min-w-0 ${side === 'left' ? 'xl:order-1' : 'xl:order-3'}`}
                >
                  <ControllerLayout
                    system={system}
                    bindings={bindingsFor(game!.system)}
                    keyLabel={keyLabel}
                    title={t('onScreenController')}
                    hint={t('controllerPlayHint')}
                    pressedLabel={t('controllerPressed')}
                    layoutLabel={t('controllerKeyboardLayout')}
                    activeActions={[
                      ...new Set([...desktopPressedActions, ...desktopKeyboardActions]),
                    ]}
                    side={side}
                    onActionPress={(actionId) => {
                      setDesktopPressedActions((current) =>
                        current.includes(actionId) ? current : [...current, actionId],
                      );
                      pressAction(actionId, true);
                    }}
                    onActionRelease={(actionId) => {
                      setDesktopPressedActions((current) =>
                        current.filter((id) => id !== actionId),
                      );
                      pressAction(actionId, false);
                    }}
                  />
                </div>
              ))}
            </>
          )}
          {isTouch && displayPanel}
        </div>

        {error && playing && (
          <div
            role="alert"
            className="ec-notice ec-notice--error flex items-start gap-2 rounded-none border-x-0 border-b-0 px-4 py-3 text-sm"
          >
            <AlertCircle className="mt-0.5 h-4 w-4 shrink-0" />
            <span className="min-w-0 flex-1">{error}</span>
            <button
              type="button"
              onClick={() => setError(null)}
              className="ec-icon-button min-h-7 min-w-7 rounded px-1 text-rose-400"
              aria-label={t('dismiss')}
            >
              ×
            </button>
          </div>
        )}

        {stateMessage && (
          <p
            role="status"
            aria-live="polite"
            className="border-t border-emerald-500/20 bg-emerald-500/5 px-4 py-2.5 text-sm text-emerald-300"
          >
            {stateMessage}
          </p>
        )}

        {!isTouch && displayPanel}

        {/* Control bar */}
        <div
          className={`bg-slate-900 border-t border-slate-800 flex items-center justify-between gap-x-3 gap-y-2 ${
            immersive ? 'flex-nowrap px-3 py-1.5' : 'flex-wrap p-3'
          }`}
        >
          <div className="flex items-center gap-2">
            {/* Pause */}
            <button
              type="button"
              onClick={togglePause}
              disabled={!playing}
              className={bar}
              aria-pressed={paused}
              title={paused ? t('resume') : t('pause')}
              aria-label={paused ? t('resume') : t('pause')}
            >
              {paused ? <Play className="w-4 h-4" /> : <Pause className="w-4 h-4" />}
            </button>

            {/* Fast-forward (2x, audio muted while active) */}
            <button
              type="button"
              onClick={toggleFastForward}
              disabled={!playing}
              className={bar}
              title={fastForward ? t('disableFastForward') : t('enableFastForward')}
              aria-label={fastForward ? t('disableFastForward') : t('enableFastForward')}
              aria-pressed={fastForward}
            >
              <FastForward className="w-4 h-4" />
            </button>

            {/* Reset */}
            <button
              type="button"
              onClick={() => sessionRef.current?.reset()}
              disabled={!playing}
              className={bar}
              title={t('restartGame')}
              aria-label={t('restartGame')}
            >
              <RotateCcw className="w-4 h-4" />
            </button>

            {/* Save state */}
            <button
              type="button"
              onClick={saveState}
              disabled={!playing || stateLoading}
              className={bar}
              title={t('saveState')}
              aria-label={t('saveState')}
            >
              <Download className="w-4 h-4" />
            </button>

            {/* Load state */}
            <button
              type="button"
              onClick={openStatePicker}
              disabled={!playing || stateLoading}
              className={bar}
              title={t('loadState')}
              aria-label={t('loadState')}
            >
              {stateLoading ? (
                <FolderOpen className="w-4 h-4 animate-pulse" />
              ) : (
                <Upload className="w-4 h-4" />
              )}
            </button>

            <input
              ref={stateInputRef}
              type="file"
              aria-label={t('loadState')}
              accept=".json,application/json"
              onChange={(event) => void loadState(event)}
              className="hidden"
            />
          </div>

          <div className={`${isTouch ? 'hidden' : 'hidden sm:flex'} items-center gap-2`}>
            <select
              value={selectedSaveSlot}
              onChange={(event) => setSelectedSaveSlot(event.target.value)}
              disabled={!playing || saveSlots.length === 0 || stateLoading}
              aria-label={t('saveStateSlot')}
              className="ec-player-select disabled:opacity-40"
            >
              <option value="">{t('saveStateSlot')}</option>
              {saveSlots.map((slot) => (
                <option key={slot.slotId} value={slot.slotId}>
                  {slot.name}
                </option>
              ))}
            </select>
            <button
              type="button"
              onClick={() => void saveToSlot()}
              disabled={!playing || stateLoading}
              className={bar}
              title={t('saveSlot')}
              aria-label={t('saveSlot')}
            >
              <Save className="w-4 h-4" />
            </button>
            <button
              type="button"
              onClick={() => {
                setNewSlotName(`Slot ${saveSlots.length + 1}`);
                setSaveDialog('create');
              }}
              disabled={!playing || stateLoading}
              className={bar}
              title={t('newSaveSlot')}
              aria-label={t('newSaveSlot')}
            >
              <Plus className="w-4 h-4" />
            </button>
            <button
              type="button"
              onClick={loadFromSlot}
              disabled={!playing || !selectedSaveSlot || stateLoading}
              className={bar}
              title={t('loadSlot')}
              aria-label={t('loadSlot')}
            >
              <FolderOpen className="w-4 h-4" />
            </button>
            <button
              type="button"
              onClick={() => setSaveDialog('delete')}
              disabled={!playing || !selectedSaveSlot || stateLoading}
              className={bar}
              title={t('deleteSlot')}
              aria-label={t('deleteSlot')}
            >
              <Trash2 className="w-4 h-4" />
            </button>
          </div>

          <details className={`${isTouch ? 'relative' : 'relative sm:hidden'}`}>
            <summary className="ec-player-summary">{t('saveStates')}</summary>
            <div className="ec-panel absolute bottom-full right-0 z-50 mb-2 flex min-w-48 flex-col gap-2 p-3">
              <label className="space-y-1 text-xs text-slate-300">
                <span>{t('saveStateSlot')}</span>
                <select
                  value={selectedSaveSlot}
                  onChange={(event) => setSelectedSaveSlot(event.target.value)}
                  disabled={!playing || saveSlots.length === 0 || stateLoading}
                  className="ec-field disabled:opacity-40"
                >
                  <option value="">{t('saveStateSlot')}</option>
                  {saveSlots.map((slot) => (
                    <option key={slot.slotId} value={slot.slotId}>
                      {slot.name}
                    </option>
                  ))}
                </select>
              </label>
              <button
                type="button"
                onClick={() => void saveToSlot()}
                disabled={!playing || stateLoading}
                className={`${bar} flex items-center gap-2`}
              >
                <Save className="h-4 w-4" />
                {t('saveSlot')}
              </button>
              <button
                type="button"
                onClick={() => {
                  setNewSlotName(`Slot ${saveSlots.length + 1}`);
                  setSaveDialog('create');
                }}
                disabled={!playing || stateLoading}
                className={`${bar} flex items-center gap-2`}
              >
                <Plus className="h-4 w-4" />
                {t('newSaveSlot')}
              </button>
              <button
                type="button"
                onClick={loadFromSlot}
                disabled={!playing || !selectedSaveSlot || stateLoading}
                className={`${bar} flex items-center gap-2`}
              >
                <FolderOpen className="h-4 w-4" />
                {t('loadSlot')}
              </button>
              <button
                type="button"
                onClick={() => setSaveDialog('delete')}
                disabled={!playing || !selectedSaveSlot || stateLoading}
                className={`${bar} flex items-center gap-2`}
              >
                <Trash2 className="h-4 w-4" />
                {t('deleteSlot')}
              </button>
            </div>
          </details>
          <div className={`flex items-center ${immersive ? 'gap-2' : 'gap-3'}`}>
            {!isTouch && (
              <button
                type="button"
                onClick={() => setDesktopControllerOpen((open) => !open)}
                aria-expanded={desktopControllerOpen}
                aria-label={t('toggleOnScreenController')}
                title={t('toggleOnScreenController')}
                disabled={!playing}
                className={`ec-player-control disabled:opacity-40 ${immersive ? 'min-h-9 min-w-9 p-1.5' : 'px-2.5 py-1.5'}`}
              >
                <Gamepad2 className="w-4 h-4" />
                <span className="hidden sm:inline">{t('onScreenController')}</span>
              </button>
            )}
            <button
              type="button"
              onClick={() => setDisplayOptionsOpen((v) => !v)}
              aria-expanded={displayOptionsOpen}
              aria-label={t('displaySettings')}
              title={t('displaySettings')}
              className={`ec-player-control ${immersive ? 'min-h-9 min-w-9 p-1.5' : 'px-2.5 py-1.5'}`}
            >
              <SlidersHorizontal className="w-4 h-4" />
              <span className="hidden sm:inline">{t('displaySettings')}</span>
            </button>

            {/* Volume */}
            <div className="flex items-center gap-2">
              <button
                type="button"
                onClick={toggleMute}
                className="ec-icon-button"
                aria-label={muted || effectiveVolume === 0 ? t('unmute') : t('mute')}
              >
                {muted || effectiveVolume === 0 ? (
                  <VolumeX className="w-4 h-4 text-rose-400" />
                ) : (
                  <Volume2 className="w-4 h-4" />
                )}
              </button>

              <input
                type="range"
                aria-label={t('volume')}
                min={0}
                max={100}
                value={muted ? 0 : effectiveVolume}
                onChange={(e) => onVolume(Number(e.target.value))}
                onPointerUp={() => void update({ volume: effectiveVolume })}
                className={`ec-player-range ${immersive ? 'hidden' : ''}`}
              />
            </div>

            {/* Fullscreen */}
            {document.fullscreenEnabled && (
              <button
                type="button"
                onClick={() => void toggleFullscreen()}
                className={bar}
                aria-label={fullscreen ? t('exitFullscreen') : t('fullscreen')}
                title={fullscreen ? t('exitFullscreen') : t('fullscreen')}
              >
                {fullscreen ? <Minimize2 className="w-4 h-4" /> : <Maximize2 className="w-4 h-4" />}
              </button>
            )}
          </div>
        </div>
      </div>

      <dialog
        ref={saveDialogRef}
        aria-labelledby="save-slot-dialog-title"
        onCancel={() => setSaveDialog(null)}
        onClose={() => setSaveDialog(null)}
        className="ec-player-dialog"
      >
        {saveDialog === 'create' ? (
          <form
            className="space-y-4 p-5"
            onSubmit={(event) => {
              event.preventDefault();
              void createSaveSlot();
            }}
          >
            <h2 id="save-slot-dialog-title" className="text-lg font-semibold">
              {t('newSaveSlot')}
            </h2>
            <label className="block space-y-2 text-sm" htmlFor="new-save-slot-name">
              <span>{t('newSaveSlotPrompt')}</span>
              <input
                id="new-save-slot-name"
                aria-label={t('newSaveSlotPrompt')}
                autoFocus
                required
                maxLength={60}
                value={newSlotName}
                onChange={(event) => setNewSlotName(event.target.value)}
                className="ec-field"
              />
            </label>
            <div className="flex justify-end gap-2">
              <button
                type="button"
                className="ec-button-secondary rounded-xl px-3 py-2 text-sm"
                onClick={() => setSaveDialog(null)}
              >
                {t('cancel')}
              </button>
              <button
                type="submit"
                disabled={stateLoading || !newSlotName.trim()}
                className="ec-button-primary px-3 py-2 text-sm disabled:opacity-50"
              >
                {t('saveSlot')}
              </button>
            </div>
          </form>
        ) : saveDialog === 'delete' ? (
          <div className="space-y-4 p-5">
            <h2 id="save-slot-dialog-title" className="text-lg font-semibold">
              {t('deleteSlot')}
            </h2>
            <p className="text-sm text-slate-300">{t('deleteSlotConfirm')}</p>
            <div className="flex justify-end gap-2">
              <button
                type="button"
                className="ec-button-secondary rounded-xl px-3 py-2 text-sm"
                onClick={() => setSaveDialog(null)}
              >
                {t('cancel')}
              </button>
              <button
                type="button"
                disabled={stateLoading}
                className="ec-button-danger rounded-xl px-3 py-2 text-sm font-medium disabled:opacity-50"
                onClick={() => void removeSaveSlot()}
              >
                {t('deleteSlot')}
              </button>
            </div>
          </div>
        ) : null}
      </dialog>

      {!immersive && (
        <p className="text-xs text-slate-400">{isTouch ? t('touchHelp') : t('keyboardHelp')}</p>
      )}
    </div>
  );
}
