import { Pause, Play } from 'lucide-react';
import type { DisplaySettings } from '../../hooks/useDisplaySettings';
import { useI18n } from '../../i18n/I18nProvider';

interface Props {
  title: string | undefined;
  display: DisplaySettings;
  gbPalette: 'native' | undefined;
  aspect: number;
  screenWidth: string;
  glowColor: string;
  playing: boolean;
  paused: boolean;
  loading: boolean;
  canStart: boolean;
  immersive: boolean;
  isTouch: boolean;
  isLandscape: boolean;
  setCanvasRef: (node: HTMLCanvasElement | null) => void;
  onStart: () => void;
}

export default function GameScreen({
  title,
  display,
  gbPalette,
  aspect,
  screenWidth,
  glowColor,
  playing,
  paused,
  loading,
  canStart,
  immersive,
  isTouch,
  isLandscape,
  setCanvasRef,
  onStart,
}: Props) {
  const { t } = useI18n();

  return (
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
          aria-label={t('gameScreen', { title: title ?? t('game') })}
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
            <span className="font-bold tracking-widest text-sm sm:text-lg">{t('pause')}</span>
          </div>
        )}

        {!playing && (
          <div className="absolute inset-0 z-30 bg-slate-950 flex items-center justify-center">
            <button
              type="button"
              onClick={() => onStart()}
              disabled={!canStart}
              className={`ec-button-primary flex items-center space-x-2 rounded-xl font-bold shadow-lg ${
                immersive ? 'px-4 py-2 text-sm' : 'px-6 py-3'
              }`}
            >
              <Play className="w-5 h-5 fill-current" />
              <span role="status" aria-live="polite">
                {loading ? t('loading') : t('startGame')}
              </span>
            </button>
          </div>
        )}
      </div>
    </div>
  );
}
