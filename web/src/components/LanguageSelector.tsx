import { useEffect, useRef, useState } from 'react';
import { Check } from 'lucide-react';
import { useI18n } from '../i18n/I18nProvider';

function FlagIcon({ country, className }: { country: 'en' | 'fr'; className?: string }) {
  if (country === 'fr') {
    return (
      <svg viewBox="0 0 24 18" className={className} aria-hidden="true" focusable="false">
        <rect width="8" height="18" fill="#1B3F8B" />
        <rect x="8" width="8" height="18" fill="#FFFFFF" />
        <rect x="16" width="8" height="18" fill="#ED2939" />
      </svg>
    );
  }

  return (
    <svg viewBox="0 0 24 18" className={className} aria-hidden="true" focusable="false">
      <rect width="24" height="18" fill="#012169" />
      <path stroke="#FFFFFF" strokeWidth="4.5" d="M0 0l24 18M24 0L0 18" />
      <path stroke="#C8102E" strokeWidth="1.8" d="M0 0l24 18M24 0L0 18" />
      <path stroke="#FFFFFF" strokeWidth="7" d="M12 0v18M0 9h24" />
      <path stroke="#C8102E" strokeWidth="4" d="M12 0v18M0 9h24" />
    </svg>
  );
}

export default function LanguageSelector({
  id,
  align = 'right',
}: {
  id: string;
  /** Edge of the button the menu is anchored to. */
  align?: 'left' | 'right';
}) {
  const { language, setLanguage, t } = useI18n();
  const [open, setOpen] = useState(false);
  const rootRef = useRef<HTMLDivElement>(null);

  useEffect(() => {
    if (!open) return;
    const onPointerDown = (event: PointerEvent) => {
      if (!rootRef.current?.contains(event.target as Node)) setOpen(false);
    };
    const onKeyDown = (event: KeyboardEvent) => {
      if (event.key === 'Escape') setOpen(false);
    };
    document.addEventListener('pointerdown', onPointerDown);
    document.addEventListener('keydown', onKeyDown);
    return () => {
      document.removeEventListener('pointerdown', onPointerDown);
      document.removeEventListener('keydown', onKeyDown);
    };
  }, [open]);

  const options = [
    { value: 'fr' as const, label: t('french') },
    { value: 'en' as const, label: t('english') },
  ];

  return (
    <div ref={rootRef} className="relative">
      <button
        id={id}
        type="button"
        aria-label={t('language')}
        aria-haspopup="menu"
        aria-expanded={open}
        aria-controls={id + '-menu'}
        onClick={() => setOpen((value) => !value)}
        className="flex size-11 items-center justify-center rounded-full text-[27px] leading-none transition-transform hover:scale-105 focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-amber-400"
      >
        <FlagIcon country={language} className="h-[18px] w-6 rounded-[2px] shadow-sm" />
      </button>
      {open && (
        <div
          id={id + '-menu'}
          role="menu"
          aria-label={t('language')}
          className={`absolute top-full z-[70] mt-2 w-44 max-w-[calc(100vw-2rem)] overflow-hidden rounded-2xl border border-slate-700/80 bg-slate-900/95 p-2 shadow-2xl shadow-black/40 backdrop-blur-xl ${align === 'left' ? 'left-0' : 'right-0'}`}
        >
          {options.map((option) => {
            const selected = language === option.value;
            return (
              <button
                key={option.value}
                type="button"
                role="menuitemradio"
                aria-checked={selected}
                onClick={() => {
                  setLanguage(option.value);
                  setOpen(false);
                }}
                className={
                  'flex w-full items-center gap-3 rounded-xl min-h-11 px-3 py-2 text-left text-sm transition-colors focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-amber-400 ' +
                  (selected
                    ? 'bg-slate-800/80 text-slate-100'
                    : 'text-slate-400 hover:bg-slate-800/60 hover:text-slate-100')
                }
              >
                <FlagIcon
                  country={option.value}
                  className="h-[18px] w-6 shrink-0 rounded-[2px] shadow-sm"
                />
                <span className="flex-1">{option.label}</span>
                {selected && (
                  <Check className="h-5 w-5 shrink-0 text-slate-200" aria-hidden="true" />
                )}
              </button>
            );
          })}
        </div>
      )}
    </div>
  );
}
