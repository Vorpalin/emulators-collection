import { useCallback, useEffect, useRef, useState } from 'react';
import { useScreenGlow } from '../hooks/useScreenGlow';
import { DEFAULT_DISPLAY, useDisplaySettings } from '../hooks/useDisplaySettings';
import { useIntegerScaleCanvas } from '../hooks/useIntegerScaleCanvas';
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
  X,
} from 'lucide-react';
import { loadLocalGame, loadRom } from '../hooks/useGames';
import { loadBattery, saveBattery } from '../lib/batteryStore';
import { restoreSaveState } from '../lib/restoreSaveState';
import {
  deleteSaveState,
  listSaveStates,
  putSaveState,
  type SaveStateRecord,
} from '../lib/saveStateStore';
import { useSettings } from '../hooks/useSettings';
import { useWakeLock } from '../hooks/useWakeLock';
import ControllerLayout from '../components/ControllerLayout';
import { useKeyLabel } from '../emulator/keyboardLayout';
import TouchControls, {
  COMPACT_LANDSCAPE_QUERY,
  useIsTouchDevice,
  useMediaQuery,
} from '../components/TouchControls';
import { useGamepadName } from '../emulator/gamepad';
import { EmulatorSession } from '../emulator/session';
import { SYSTEMS } from '../emulator/systems';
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
  const [saveSlots, setSaveSlots] = useState<SaveStateRecord[]>([]);
  const [selectedSaveSlot, setSelectedSaveSlot] = useState('');
  const [saveDialog, setSaveDialog] = useState<'create' | 'delete' | null>(null);
  const [newSlotName, setNewSlotName] = useState('');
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

  useEffect(() => {
    if (!game?.id) {
      setSaveSlots([]);
      setSelectedSaveSlot('');
      return;
    }
    let cancelled = false;
    listSaveStates(game.id)
      .then((slots) => {
        if (cancelled) return;
        setSaveSlots(slots);
        setSelectedSaveSlot((current) =>
          slots.some((slot) => slot.slotId === current) ? current : (slots[0]?.slotId ?? ''),
        );
      })
      .catch((e) => {
        if (!cancelled) setError(e instanceof Error ? e.message : String(e));
      });
    return () => {
      cancelled = true;
    };
  }, [game?.id]);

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

    const bindings = bindingsFor(game.system);
    const updateActiveActions = () => {
      const pressedKeys = desktopPhysicalKeysRef.current;
      const active = Object.entries(bindings)
        .filter(([, keys]) => keys.some((code) => pressedKeys.has(code)))
        .map(([actionId]) => actionId);
      setDesktopKeyboardActions((current) =>
        current.length === active.length && current.every((action, index) => action === active[index])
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
  }, [status, paused, game?.system, desktopControllerOpen, isTouch, bindingsFor]);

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

  const saveToSlot = async () => {
    const session = sessionRef.current;
    if (!session || !game) return;
    setStateLoading(true);
    setError(null);
    try {
      const existing = saveSlots.find((slot) => slot.slotId === selectedSaveSlot);
      const slotId = existing?.slotId ?? crypto.randomUUID();
      const name = existing?.name ?? `Slot ${saveSlots.length + 1}`;
      await putSaveState(game.id, slotId, name, session.saveState());
      const slots = await listSaveStates(game.id);
      setSaveSlots(slots);
      setSelectedSaveSlot(slotId);
      setStateMessage(t('saveSlotSaved'));
    } catch (e) {
      setError(e instanceof Error ? e.message : String(e));
    } finally {
      setStateLoading(false);
    }
  };

  const createSaveSlot = async () => {
    const session = sessionRef.current;
    if (!session || !game) return;
    const name = newSlotName.trim();
    if (!name) return;
    setStateLoading(true);
    setError(null);
    try {
      const slotId = crypto.randomUUID();
      await putSaveState(game.id, slotId, name, session.saveState());
      const slots = await listSaveStates(game.id);
      setSaveSlots(slots);
      setSelectedSaveSlot(slotId);
      setStateMessage(t('saveSlotSaved'));
      setSaveDialog(null);
      setNewSlotName('');
    } catch (e) {
      setError(e instanceof Error ? e.message : String(e));
    } finally {
      setStateLoading(false);
    }
  };

  const loadFromSlot = () => {
    const session = sessionRef.current;
    const slot = saveSlots.find((item) => item.slotId === selectedSaveSlot);
    if (!session || !slot) return;
    try {
      if (!restoreSaveState(session, slot.data)) throw new Error(t('saveStateLoadFailed'));
      setPaused(session.isPaused);
      setStateMessage(t('loadSlotLoaded'));
    } catch (e) {
      setPaused(session.isPaused);
      setError(e instanceof Error ? e.message : String(e));
    }
  };

  const removeSaveSlot = async () => {
    if (!game || !selectedSaveSlot) return;
    const slot = saveSlots.find((item) => item.slotId === selectedSaveSlot);
    if (!slot) return;
    try {
      await deleteSaveState(game.id, selectedSaveSlot);
      const slots = await listSaveStates(game.id);
      setSaveSlots(slots);
      setSelectedSaveSlot(slots[0]?.slotId ?? '');
      setStateMessage(t('deleteSlotDone'));
      setSaveDialog(null);
    } catch (e) {
      setError(e instanceof Error ? e.message : String(e));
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
          className="flex items-start space-x-3 rounded-xl border border-rose-500/40 bg-rose-500/10 p-4 text-sm text-rose-300"
        >
          <AlertCircle className="w-5 h-5 shrink-0 mt-0.5" />
          <span>{error}</span>
        </div>

        <Link to="/" className="text-sm text-cyan-400 hover:underline">
          ← {t('returnLibrary')}
        </Link>
      </div>
    );
  }

  const system = game ? SYSTEMS[game.system] : null;
  const nativeAspect = system?.displayAspect ?? 1;
  const aspect = display.ratio === '8:7' ? 8 / 7 : display.ratio === '4:3' ? 4 / 3 : nativeAspect;
  const playing = status === 'playing';

  // Width of the game screen. It is bounded by the available *height* so the
  // whole screen stays visible: in the immersive (landscape phone) layout the
  // title bar and the control bar are subtracted from the dynamic viewport.
  const screenWidth = immersive
    ? `min(100%, calc((100dvh - 6rem) * ${aspect}))`
    : `min(100%, calc(${isLandscape && isTouch ? 52 : 65}dvh * ${aspect}))`;

  const bar = `${
    immersive ? 'p-1.5' : 'p-2'
  } bg-slate-800 hover:bg-slate-700 disabled:opacity-50 text-slate-200 rounded-lg transition`;

  // On touch devices the display options open as an overlay on top of the
  // screen area (scrollable, never taller than that area) so they do not push
  // the controls out of the viewport. On desktop they stay in the page flow.
  const displayPanel = displayOptionsOpen && (
    <section
      aria-label={t('displaySettings')}
      className={
        'grid grid-cols-2 gap-x-3 gap-y-2 p-3 text-sm sm:grid-cols-3 sm:p-4 lg:grid-cols-4 ' +
        (isTouch
          ? 'absolute inset-x-0 bottom-0 z-40 max-h-full overflow-y-auto overscroll-contain border-t border-slate-700 bg-slate-950/85 shadow-2xl backdrop-blur-md'
          : 'border-t border-slate-800 bg-slate-950')
      }
    >
      <div className="col-span-full flex items-start justify-between gap-2">
        <p className="text-xs text-slate-400">
          {t('displayPerConsole', { console: system?.label ?? '' })}
        </p>
        <button
          type="button"
          onClick={() => setDisplayOptionsOpen(false)}
          aria-label={t('dismiss')}
          className="shrink-0 rounded-lg p-1 text-slate-400 transition hover:bg-slate-800 hover:text-slate-100"
        >
          <X className="h-4 w-4" />
        </button>
      </div>
      <label className="flex min-h-8 items-center gap-2">
        <input
          type="checkbox"
          checked={display.scanlines}
          onChange={(e) => setDisplay((d) => ({ ...d, scanlines: e.target.checked }))}
        />{' '}
        {t('scanlines')}
      </label>
      <label className="flex min-h-8 items-center gap-2">
        <input
          type="checkbox"
          checked={display.curvature}
          onChange={(e) => setDisplay((d) => ({ ...d, curvature: e.target.checked }))}
        />{' '}
        {t('crtCurvature')}
      </label>
      <label className="flex min-h-8 items-center gap-2">
        <input
          type="checkbox"
          checked={display.blur}
          onChange={(e) => setDisplay((d) => ({ ...d, blur: e.target.checked }))}
        />{' '}
        {t('softBlur')}
      </label>
      <label className="flex min-h-8 items-center gap-2">
        <input
          type="checkbox"
          checked={display.integerScale}
          onChange={(e) => setDisplay((d) => ({ ...d, integerScale: e.target.checked }))}
        />{' '}
        {t('integerScaling')}
      </label>
      <label className="flex min-h-8 items-center gap-2">
        <input
          type="checkbox"
          checked={display.glow}
          onChange={(e) => setDisplay((d) => ({ ...d, glow: e.target.checked }))}
        />{' '}
        {t('screenGlow')}
      </label>
      {game?.system === 'nes' && (
        <label className="flex flex-col gap-1">
          {t('aspectRatio')}
          <select
            className="w-full rounded bg-slate-800 p-1.5"
            value={display.ratio}
            onChange={(e) => setDisplay((d) => ({ ...d, ratio: e.target.value }))}
          >
            <option value="native">{t('nativeRatio')}</option>
            <option value="8:7">8:7 (NES)</option>
            <option value="4:3">4:3</option>
          </select>
        </label>
      )}
      {game?.system === 'gameboy' && !isColorGameBoy && (
        <label className="flex flex-col gap-1">
          {t('gameBoyPalette')}
          <select
            className="w-full rounded bg-slate-800 p-1.5"
            value={display.palette}
            onChange={(e) => setDisplay((d) => ({ ...d, palette: e.target.value }))}
          >
            <option value="native">{t('originalPalette')}</option>
            <option value="gb-green">{t('classicGreen')}</option>
            <option value="gb-gray">{t('grayscale')}</option>
            <option value="gb-blue">{t('bluePalette')}</option>
          </select>
        </label>
      )}
      <label className="flex flex-col gap-1">
        {t('deviceFrame')}
        <select
          className="w-full rounded bg-slate-800 p-1.5"
          value={display.deviceFrame}
          onChange={(e) => setDisplay((d) => ({ ...d, deviceFrame: e.target.value }))}
        >
          <option value="none">{t('noFrame')}</option>
          <option value="gameboy">Game Boy</option>
          <option value="arcade">{t('arcadeFrame')}</option>
        </select>
      </label>
      <button
        type="button"
        className="self-end rounded border border-slate-700 px-3 py-1.5"
        onClick={() => setDisplay(DEFAULT_DISPLAY)}
      >
        {t('resetDisplay')}
      </button>
    </section>
  );

  return (
    <div className="space-y-4">
      {!immersive && (
        <Link
          to="/"
          className="inline-flex items-center space-x-1.5 text-sm text-slate-400 hover:text-cyan-400"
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
                className="shrink-0 rounded-lg p-1 text-slate-400 transition hover:text-cyan-400"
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
        </div>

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
                        className={`bg-cyan-500 hover:bg-cyan-400 disabled:bg-slate-800 disabled:text-slate-500 text-slate-950 font-bold rounded-xl shadow-lg flex items-center space-x-2 transition ${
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
            <div className="min-w-0 xl:order-1">
              <ControllerLayout
                system={system}
                bindings={bindingsFor(game!.system)}
                keyLabel={keyLabel}
                title={t('onScreenController')}
                hint={t('controllerPlayHint')}
                pressedLabel={t('controllerPressed')}
                layoutLabel={t('controllerKeyboardLayout')}
                activeActions={[...new Set([...desktopPressedActions, ...desktopKeyboardActions])]}
                side="left"
                onActionPress={(actionId) => {
                  setDesktopPressedActions((current) =>
                    current.includes(actionId) ? current : [...current, actionId],
                  );
                  pressAction(actionId, true);
                }}
                onActionRelease={(actionId) => {
                  setDesktopPressedActions((current) => current.filter((id) => id !== actionId));
                  pressAction(actionId, false);
                }}
              />
            </div>
          )}
          {!isTouch && desktopControllerOpen && playing && !paused && system && (
            <div className="min-w-0 xl:order-3">
              <ControllerLayout
                system={system}
                bindings={bindingsFor(game!.system)}
                keyLabel={keyLabel}
                title={t('onScreenController')}
                hint={t('controllerPlayHint')}
                pressedLabel={t('controllerPressed')}
                layoutLabel={t('controllerKeyboardLayout')}
                activeActions={[...new Set([...desktopPressedActions, ...desktopKeyboardActions])]}
                side="right"
                onActionPress={(actionId) => {
                  setDesktopPressedActions((current) =>
                    current.includes(actionId) ? current : [...current, actionId],
                  );
                  pressAction(actionId, true);
                }}
                onActionRelease={(actionId) => {
                  setDesktopPressedActions((current) => current.filter((id) => id !== actionId));
                  pressAction(actionId, false);
                }}
              />
            </div>
          )}
          {isTouch && displayPanel}
        </div>

        {error && playing && (
          <div
            role="alert"
            className="flex items-start gap-2 border-t border-rose-500/30 bg-rose-500/10 px-4 py-3 text-sm text-rose-300"
          >
            <AlertCircle className="mt-0.5 h-4 w-4 shrink-0" />
            <span className="min-w-0 flex-1">{error}</span>
            <button
              type="button"
              onClick={() => setError(null)}
              className="rounded px-1 text-rose-200 transition hover:bg-rose-500/20"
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
              className={`${bar} ${fastForward ? 'bg-amber-500/20 text-amber-300 border-amber-400/40' : ''}`}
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
              accept=".json,application/json"
              onChange={(event) => void loadState(event)}
              className="hidden"
            />
          </div>

          <div className="hidden items-center gap-2 sm:flex">
            <select
              value={selectedSaveSlot}
              onChange={(event) => setSelectedSaveSlot(event.target.value)}
              disabled={!playing || saveSlots.length === 0 || stateLoading}
              aria-label={t('saveStateSlot')}
              className="max-w-32 rounded-lg border border-slate-600 bg-slate-900 px-2 py-1.5 text-xs text-slate-200 disabled:opacity-40"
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

          <details className="relative sm:hidden">
            <summary className="cursor-pointer list-none rounded-lg border border-slate-600 bg-slate-900 px-2.5 py-2 text-xs text-slate-200 focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-cyan-400">
              {t('saveStates')}
            </summary>
            <div className="absolute bottom-full right-0 z-50 mb-2 flex min-w-48 flex-col gap-2 rounded-xl border border-slate-700 bg-slate-900 p-3 shadow-xl">
              <label className="space-y-1 text-xs text-slate-300">
                <span>{t('saveStateSlot')}</span>
                <select
                  value={selectedSaveSlot}
                  onChange={(event) => setSelectedSaveSlot(event.target.value)}
                  disabled={!playing || saveSlots.length === 0 || stateLoading}
                  className="w-full rounded-lg border border-slate-600 bg-slate-950 px-2 py-2 text-slate-200 disabled:opacity-40"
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
          <div className="flex items-center gap-3">
            {!isTouch && (
              <button
                type="button"
                onClick={() => setDesktopControllerOpen((open) => !open)}
                aria-expanded={desktopControllerOpen}
                aria-label={t('toggleOnScreenController')}
                title={t('toggleOnScreenController')}
                disabled={!playing}
                className={`inline-flex items-center gap-1.5 rounded-lg border border-violet-500/40 text-xs text-violet-300 disabled:opacity-40 ${immersive ? 'p-1.5' : 'px-2.5 py-1.5'}`}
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
              className={`inline-flex items-center gap-1.5 rounded-lg border border-cyan-500/40 text-xs text-cyan-400 ${
                immersive ? 'p-1.5' : 'px-2.5 py-1.5'
              }`}
            >
              <SlidersHorizontal className="w-4 h-4" />
              <span className="hidden sm:inline">{t('displaySettings')}</span>
            </button>

            {/* Volume */}
            <div className="flex items-center gap-2">
              <button
                type="button"
                onClick={toggleMute}
                className="text-slate-400 hover:text-slate-200"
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
                className="w-16 sm:w-20 accent-cyan-500 h-1 bg-slate-800 rounded"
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
        className="w-[min(92vw,28rem)] rounded-2xl border border-slate-700 bg-slate-900 p-0 text-slate-100 shadow-2xl backdrop:bg-slate-950/70"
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
                autoFocus
                required
                maxLength={60}
                value={newSlotName}
                onChange={(event) => setNewSlotName(event.target.value)}
                className="w-full rounded-lg border border-slate-600 bg-slate-950 px-3 py-2 text-slate-100"
              />
            </label>
            <div className="flex justify-end gap-2">
              <button
                type="button"
                className="rounded-lg border border-slate-600 px-3 py-2 text-sm"
                onClick={() => setSaveDialog(null)}
              >
                {t('cancel')}
              </button>
              <button
                type="submit"
                disabled={stateLoading || !newSlotName.trim()}
                className="rounded-lg bg-cyan-600 px-3 py-2 text-sm font-medium disabled:opacity-50"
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
                className="rounded-lg border border-slate-600 px-3 py-2 text-sm"
                onClick={() => setSaveDialog(null)}
              >
                {t('cancel')}
              </button>
              <button
                type="button"
                disabled={stateLoading}
                className="rounded-lg bg-rose-600 px-3 py-2 text-sm font-medium disabled:opacity-50"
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
