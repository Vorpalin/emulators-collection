import { useCallback, useEffect, useRef, useState } from 'react';
import { Link, useParams } from 'react-router-dom';
import { AlertCircle, ArrowLeft } from 'lucide-react';
import { useScreenGlow } from '../hooks/useScreenGlow';
import { useDisplaySettings } from '../hooks/useDisplaySettings';
import { useIntegerScaleCanvas } from '../hooks/useIntegerScaleCanvas';
import { useSaveSlots } from '../hooks/useSaveSlots';
import { useSettings } from '../hooks/useSettings';
import { useGameLoader } from '../hooks/player/useGameLoader';
import { useEmulatorSession } from '../hooks/player/useEmulatorSession';
import { useRuntimeAccess } from '../hooks/player/useRuntimeAccess';
import { useDesktopController } from '../hooks/player/useDesktopController';
import { useStateFiles } from '../hooks/player/useStateFiles';
import { useFullscreen } from '../hooks/player/useFullscreen';
import { useAuth } from '../auth/AuthProvider';
import ControllerLayout from '../components/ControllerLayout';
import DisplayPanel from '../components/DisplayPanel';
import TouchControls, {
  COMPACT_LANDSCAPE_QUERY,
  useIsTouchDevice,
  useMediaQuery,
} from '../components/TouchControls';
import GameScreen from '../components/player/GameScreen';
import PlayerControlBar from '../components/player/PlayerControlBar';
import PlayerTitleBar from '../components/player/PlayerTitleBar';
import RuntimeBanners from '../components/player/RuntimeBanners';
import SaveSlotDialog from '../components/player/SaveSlotDialog';
import { useKeyLabel } from '../emulator/keyboardLayout';
import { useGamepadName } from '../emulator/gamepad';
import { SYSTEMS } from '../emulator/systems';
import { restoreSaveState } from '../lib/restoreSaveState';
import { captureThumbnail } from '../lib/thumbnail';
import { useI18n } from '../i18n/I18nProvider';

/**
 * Game player page. It only wires the player hooks to the player components.
 * @returns The player page.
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
  const { t, language } = useI18n();
  const keyLabel = useKeyLabel(language);

  const loader = useGameLoader(gameId);
  const { game, rom, status, error, setError } = loader;
  const playing = status === 'playing';

  useEffect(() => {
    const pageTitle = game?.title ?? (status === 'error' ? t('gameUnavailable') : t('loading'));
    document.title = `${pageTitle} · PortalByte`;
  }, [game?.title, status, t]);

  // Game Boy Color games (cartridge header flag 0x80/0xC0 at 0x143) render in
  // real colours, so the monochrome Game Boy palettes do not apply to them.
  const isColorGameBoy =
    game?.system === 'gameboy' && !!rom && (rom[0x143] === 0x80 || rom[0x143] === 0xc0);
  const gbPalette = isColorGameBoy ? 'native' : undefined;

  const [stateLoading, setStateLoading] = useState(false);
  const [stateMessage, setStateMessage] = useState<string | null>(null);

  const systemDefinition = game ? SYSTEMS[game.system] : null;
  const displayCount = systemDefinition?.displayCount ?? 1;
  const canvasRef = useRef<HTMLCanvasElement>(null);
  const secondaryCanvasRef = useRef<HTMLCanvasElement>(null);
  const [canvas, setCanvas] = useState<HTMLCanvasElement | null>(null);
  const [secondaryCanvas, setSecondaryCanvas] = useState<HTMLCanvasElement | null>(null);
  const setCanvasRef = useCallback((node: HTMLCanvasElement | null) => {
    canvasRef.current = node;
    setCanvas(node);
  }, []);
  const setSecondaryCanvasRef = useCallback((node: HTMLCanvasElement | null) => {
    secondaryCanvasRef.current = node;
    setSecondaryCanvas(node);
  }, []);
  const frameRef = useRef<HTMLDivElement>(null);

  const playback = useEmulatorSession({
    ...loader,
    gameId,
    canvasRef,
    canvases: [canvasRef, secondaryCanvasRef],
    bindingsFor,
    defaultVolume: settings.volume,
  });
  const { sessionRef, paused, setPaused, effectiveVolume } = playback;
  const runtime = useRuntimeAccess({
    gameId,
    game,
    playing,
    sessionRef,
    setError,
    setMessage: setStateMessage,
  });
  const controller = useDesktopController({
    gameId,
    game,
    status,
    paused,
    isTouch,
    bindingsFor,
    pressAction: playback.pressAction,
  });
  const files = useStateFiles({
    game,
    sessionRef,
    setPaused,
    setBusy: setStateLoading,
    setError,
    setMessage: setStateMessage,
  });
  const screen = useFullscreen(frameRef, setError);

  const { display, setDisplay } = useDisplaySettings(game?.system);
  const [displayOptionsOpen, setDisplayOptionsOpen] = useState(false);
  const glowColor = useScreenGlow(canvas, display.glow, playing);

  useIntegerScaleCanvas(canvas, display.integerScale);
  useIntegerScaleCanvas(secondaryCanvas, display.integerScale);

  const slots = useSaveSlots({
    gameId: game?.id,
    getState: () => sessionRef.current?.saveState() ?? null,
    getThumbnail: () => captureThumbnail(canvasRef.current),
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

  // Freeze the game while the save dialog is open, then resume it if it was running.
  const dialogOpen = slots.saveDialog !== null;
  useEffect(() => {
    const session = sessionRef.current;
    if (!dialogOpen || !session || session.isPaused) return;
    session.pause();
    setPaused(true);
    return () => {
      if (session.isDestroyed) return;
      session.resume();
      setPaused(false);
    };
  }, [dialogOpen, sessionRef, setPaused]);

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

        <Link
          to="/"
          aria-label={t('returnLibrary')}
          className="inline-flex min-h-12 items-center gap-3 self-start rounded-full border border-cyan-500/60 px-5 py-3 text-sm font-medium text-slate-100 transition-colors hover:border-cyan-400 hover:bg-cyan-400/10 hover:text-white focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-cyan-400 focus-visible:ring-offset-2 focus-visible:ring-offset-slate-950 sm:text-base"
        >
          <ArrowLeft className="h-5 w-5" aria-hidden="true" />
          <span>{t('returnLibrary')}</span>
        </Link>
      </div>
    );
  }

  const system = systemDefinition;
  const nativeAspect = system?.displayAspect ?? 1;
  const aspect =
    system?.aspectRatios?.find((option) => option.value === display.ratio)?.aspect ?? nativeAspect;

  // Width of the game screen. It is bounded by the available *height* so the
  // whole screen stays visible: in the immersive (landscape phone) layout the
  // title bar and the control bar are subtracted from the dynamic viewport.
  // Side by side screens are twice as wide; stacked screens must share the height.
  const widthMultiplier = displayCount > 1 ? (isLandscape ? 2 : 0.5) : 1;
  const screenWidth = immersive
    ? `min(100%, calc((100dvh - 6rem) * ${aspect} * ${widthMultiplier}))`
    : `min(100%, calc(${isLandscape && isTouch ? 52 : 65}dvh * ${aspect} * ${widthMultiplier}))`;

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
          aria-label={t('returnLibrary')}
          className="inline-flex min-h-12 items-center gap-3 rounded-full border border-cyan-500/60 px-5 py-3 text-sm font-medium text-slate-100 transition-colors hover:border-cyan-400 hover:bg-cyan-400/10 hover:text-white focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-cyan-400 focus-visible:ring-offset-2 focus-visible:ring-offset-slate-950 sm:text-base"
        >
          <ArrowLeft className="h-5 w-5" aria-hidden="true" />
          <span>{t('returnLibrary')}</span>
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
        <PlayerTitleBar
          title={game?.title}
          system={system}
          gamepad={gamepad}
          immersive={immersive}
          playing={playing}
          paused={paused}
          guest={guest}
          runtime={runtime}
        />
        <RuntimeBanners runtime={runtime} />

        {/* Game screen and optional desktop controller. On wide screens the
            controller sits beside the game instead of pushing it below. */}
        <div
          className={
            'relative ' +
            (immersive ? 'min-h-0 flex-1 ' : '') +
            (!isTouch && controller.open && playing && !paused
              ? 'grid grid-cols-1 items-center gap-3 xl:grid-cols-[minmax(140px,180px)_minmax(0,1fr)_minmax(140px,180px)] xl:gap-4 xl:p-4'
              : '')
          }
        >
          <div className="min-w-0 xl:order-2">
            <TouchControls
              system={system}
              enabled={isTouch}
              disabled={!playing || paused}
              onAction={playback.pressAction}
            >
              <GameScreen
                title={game?.title}
                display={display}
                gbPalette={gbPalette}
                aspect={aspect}
                screenWidth={screenWidth}
                glowColor={glowColor}
                playing={playing}
                paused={paused}
                loading={status === 'loading' || settingsLoading}
                canStart={status === 'ready' && !settingsLoading}
                immersive={immersive}
                isTouch={isTouch}
                isLandscape={isLandscape}
                displayCount={displayCount}
                setCanvasRef={setCanvasRef}
                setSecondaryCanvasRef={setSecondaryCanvasRef}
                onStart={() => void playback.start()}
              />
            </TouchControls>
          </div>

          {!isTouch && controller.open && playing && !paused && system && (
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
                    activeActions={controller.activeActions}
                    side={side}
                    onActionPress={controller.press}
                    onActionRelease={controller.release}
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

        <PlayerControlBar
          playback={playback}
          files={files}
          slots={slots}
          controller={controller}
          screen={screen}
          playing={playing}
          stateLoading={stateLoading}
          immersive={immersive}
          isTouch={isTouch}
          displayOptionsOpen={displayOptionsOpen}
          toggleDisplayOptions={() => setDisplayOptionsOpen((open) => !open)}
          onVolumeCommit={() => void update({ volume: effectiveVolume })}
        />
      </div>

      <SaveSlotDialog
        slots={slots}
        stateLoading={stateLoading}
        onNewSlot={() => {
          slots.setNewSlotName(`Slot ${slots.saveSlots.length + 1}`);
          slots.setSaveDialog('create');
        }}
      />

      {!immersive && (
        <p className="text-xs text-slate-400">{isTouch ? t('touchHelp') : t('keyboardHelp')}</p>
      )}
    </div>
  );
}
