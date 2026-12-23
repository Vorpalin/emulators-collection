import { ImageOff } from 'lucide-react';
import type { SaveStateRecord } from '../../lib/saveStateStore';
import { useI18n } from '../../i18n/I18nProvider';

interface Props {
  slots: SaveStateRecord[];
  selected: string;
  onSelect: (slotId: string) => void;
}

/** Selectable list of save slots with their thumbnails. */
export default function SaveSlotList({ slots, selected, onSelect }: Props) {
  const { t, language } = useI18n();

  if (slots.length === 0) return <p className="text-sm text-slate-400">{t('noSaveSlots')}</p>;

  return (
    <fieldset className="max-h-[45dvh] space-y-2 overflow-y-auto">
      <legend className="sr-only">{t('saveStateSlot')}</legend>
      {slots.map((slot) => (
        <label
          key={slot.slotId}
          className="flex cursor-pointer items-center gap-3 rounded-xl border border-slate-700 p-2 has-[:checked]:border-amber-400 has-[:focus-visible]:outline has-[:focus-visible]:outline-2 has-[:focus-visible]:outline-amber-400"
        >
          <input
            type="radio"
            name="save-slot"
            className="sr-only"
            aria-label={slot.name}
            checked={slot.slotId === selected}
            onChange={() => onSelect(slot.slotId)}
          />
          <span className="flex h-16 w-24 shrink-0 items-center justify-center overflow-hidden rounded-lg bg-black">
            {slot.thumbnail ? (
              <img src={slot.thumbnail} alt="" className="h-full w-full object-contain" />
            ) : (
              <ImageOff className="h-5 w-5 text-slate-500" aria-hidden="true" />
            )}
          </span>
          <span className="min-w-0">
            <span className="block truncate text-sm font-medium">{slot.name}</span>
            <time
              className="block text-xs text-slate-400"
              dateTime={new Date(slot.updatedAt).toISOString()}
            >
              {new Date(slot.updatedAt).toLocaleString(language === 'fr' ? 'fr-FR' : 'en-US', {
                dateStyle: 'medium',
                timeStyle: 'short',
              })}
            </time>
          </span>
        </label>
      ))}
    </fieldset>
  );
}
