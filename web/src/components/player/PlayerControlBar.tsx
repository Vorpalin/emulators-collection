import {
  Download,
  FolderOpen,
  FastForward,
  Gamepad2,
  Images,
  Maximize2,
  Minimize2,
  Pause,
  Play,
  RotateCcw,
  Save,
  SlidersHorizontal,
  Upload,
  Volume2,
  VolumeX,
} from 'lucide-react';
import type { useDesktopController } from '../../hooks/player/useDesktopController';
import type { useEmulatorSession } from '../../hooks/player/useEmulatorSession';
import type { useFullscreen } from '../../hooks/player/useFullscreen';
import type { useStateFiles } from '../../hooks/player/useStateFiles';
import type { useSaveSlots } from '../../hooks/useSaveSlots';
import { useI18n } from '../../i18n/I18nProvider';

interface Props {
  playback: ReturnType<typeof useEmulatorSession>;
  files: ReturnType<typeof useStateFiles>;
  slots: ReturnType<typeof useSaveSlots>;
  controller: ReturnType<typeof useDesktopController>;
  screen: ReturnType<typeof useFullscreen>;
  playing: boolean;
  stateLoading: boolean;
  immersive: boolean;
  isTouch: boolean;
  displayOptionsOpen: boolean;
  toggleDisplayOptions: () => void;
  onVolumeCommit: () => void;
}

export default function PlayerControlBar({
  playback,
  files,
  slots,
  controller,
  screen,
  playing,
  stateLoading,
  immersive,
  isTouch,
  displayOptionsOpen,
  toggleDisplayOptions,
  onVolumeCommit,
}: Props) {
  const { t } = useI18n();
  const {
    paused,
    fastForward,
    muted,
    effectiveVolume,
    reset,
    togglePause,
    toggleFastForward,
    toggleMute,
    onVolume,
  } = playback;
  const { fullscreen, toggleFullscreen } = screen;
  const bar = `ec-player-control ${immersive ? 'min-h-9 min-w-9 p-1.5' : 'p-2'}`;

  return (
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
          onClick={reset}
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
          onClick={files.saveState}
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
          onClick={files.openStatePicker}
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
          ref={files.stateInputRef}
          type="file"
          aria-label={t('loadState')}
          accept=".json,application/json"
          onChange={(event) => void files.loadState(event)}
          className="hidden"
        />
      </div>

      <div className="flex items-center gap-2">
        <button
          type="button"
          onClick={() => void slots.saveToSlot()}
          disabled={!playing || stateLoading}
          className={bar}
          title={t('saveSlot')}
          aria-label={t('saveSlot')}
        >
          <Save className="w-4 h-4" />
        </button>
        <button
          type="button"
          onClick={() => slots.setSaveDialog('manage')}
          disabled={!playing || stateLoading}
          className={`${bar} flex items-center gap-2`}
          aria-haspopup="dialog"
          title={t('saveStates')}
          aria-label={t('saveStates')}
        >
          <Images className="w-4 h-4" />
          <span className="hidden sm:inline">{t('saveStates')}</span>
        </button>
      </div>

      <div className={`flex items-center ${immersive ? 'gap-2' : 'gap-3'}`}>
        {!isTouch && (
          <button
            type="button"
            onClick={() => controller.toggle()}
            aria-expanded={controller.open}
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
          onClick={() => toggleDisplayOptions()}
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
            onPointerUp={onVolumeCommit}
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
  );
}
