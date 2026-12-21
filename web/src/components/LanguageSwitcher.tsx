import { Languages } from 'lucide-react';
import { useI18n } from '../i18n/I18nProvider';

export default function LanguageSwitcher() {
  const { language, setLanguage, t } = useI18n();

  return (
    <label className="inline-flex min-h-10 items-center gap-2 rounded-xl border border-line bg-surface px-3 text-xs text-muted transition-colors focus-within:ring-2 focus-within:ring-amber-400">
      <Languages className="h-4 w-4 shrink-0" aria-hidden="true" />
      <span className="sr-only">{t('language')}</span>
      <select
        value={language}
        onChange={(event) => setLanguage(event.target.value as typeof language)}
        aria-label={t('language')}
        className="w-[4.25rem] cursor-pointer appearance-none bg-transparent py-1 text-xs font-semibold text-slate-700 outline-none dark:text-slate-200"
      >
        <option value="en">EN</option>
        <option value="fr">FR</option>
      </select>
    </label>
  );
}
