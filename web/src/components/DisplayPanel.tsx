import type { Dispatch, SetStateAction } from 'react';
import { DEFAULT_DISPLAY, type DisplaySettings } from '../hooks/useDisplaySettings';
import type { SystemDef } from '../emulator/systems';
import { useI18n } from '../i18n/I18nProvider';

interface Props {
  open: boolean;
  display: DisplaySettings;
  setDisplay: Dispatch<SetStateAction<DisplaySettings>>;
  system: SystemDef | null;
  isTouch: boolean;
  isColorGameBoy: boolean;
  onClose: () => void;
}

/** Display preferences for the currently loaded emulator system. */
export default function DisplayPanel({
  open,
  display,
  setDisplay,
  system,
  isTouch,
  isColorGameBoy,
  onClose,
}: Props) {
  const { t } = useI18n();
  if (!open) return null;

  return (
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
          onClick={onClose}
          aria-label={t('dismiss')}
          className="shrink-0 rounded-lg p-1 text-slate-400 transition hover:bg-slate-800 hover:text-slate-100"
        >
          <span aria-hidden="true">×</span>
        </button>
      </div>
      <label className="flex min-h-8 items-center gap-2">
        <input
          type="checkbox"
          checked={display.scanlines}
          onChange={(event) =>
            setDisplay((current) => ({ ...current, scanlines: event.target.checked }))
          }
        />{' '}
        {t('scanlines')}
      </label>
      <label className="flex min-h-8 items-center gap-2">
        <input
          type="checkbox"
          checked={display.curvature}
          onChange={(event) =>
            setDisplay((current) => ({ ...current, curvature: event.target.checked }))
          }
        />{' '}
        {t('crtCurvature')}
      </label>
      <label className="flex min-h-8 items-center gap-2">
        <input
          type="checkbox"
          checked={display.blur}
          onChange={(event) =>
            setDisplay((current) => ({ ...current, blur: event.target.checked }))
          }
        />{' '}
        {t('softBlur')}
      </label>
      <label className="flex min-h-8 items-center gap-2">
        <input
          type="checkbox"
          checked={display.integerScale}
          onChange={(event) =>
            setDisplay((current) => ({ ...current, integerScale: event.target.checked }))
          }
        />{' '}
        {t('integerScaling')}
      </label>
      <label className="flex min-h-8 items-center gap-2">
        <input
          type="checkbox"
          checked={display.glow}
          onChange={(event) => setDisplay((current) => ({ ...current, glow: event.target.checked }))}
        />{' '}
        {t('screenGlow')}
      </label>
      {system?.aspectRatios && system.aspectRatios.length > 0 && (
        <label className="flex flex-col gap-1">
          {t('aspectRatio')}
          <select
            className="w-full rounded bg-slate-800 p-1.5"
            value={display.ratio}
            onChange={(event) =>
              setDisplay((current) => ({ ...current, ratio: event.target.value }))
            }
          >
            <option value="native">{t('nativeRatio')}</option>
            {system.aspectRatios.map((option) => (
              <option key={option.value} value={option.value}>
                {t(option.label)}
              </option>
            ))}
          </select>
        </label>
      )}
      {system?.palettes && system.palettes.length > 0 && !isColorGameBoy && (
        <label className="flex flex-col gap-1">
          {t('gameBoyPalette')}
          <select
            className="w-full rounded bg-slate-800 p-1.5"
            value={display.palette}
            onChange={(event) =>
              setDisplay((current) => ({ ...current, palette: event.target.value }))
            }
          >
            <option value="native">{t('originalPalette')}</option>
            {system.palettes.map((palette) => (
              <option key={palette.value} value={palette.value}>
                {t(palette.label)}
              </option>
            ))}
          </select>
        </label>
      )}
      <label className="flex flex-col gap-1">
          {t('aspectRatio')}
          <select
            className="w-full rounded bg-slate-800 p-1.5"
            value={display.ratio}
            onChange={(event) => setDisplay((current) => ({ ...current, ratio: event.target.value }))}
          >
            <option value="native">{t('nativeRatio')}</option>
            <option value="8:7">8:7 (NES)</option>
            <option value="4:3">4:3</option>
          </select>
        </label>
      )}
      {system?.id === 'gameboy' && !isColorGameBoy && (
        <label className="flex flex-col gap-1">
          {t('gameBoyPalette')}
          <select
            className="w-full rounded bg-slate-800 p-1.5"
            value={display.palette}
            onChange={(event) =>
              setDisplay((current) => ({ ...current, palette: event.target.value }))
            }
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
          onChange={(event) =>
            setDisplay((current) => ({ ...current, deviceFrame: event.target.value }))
          }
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
}
