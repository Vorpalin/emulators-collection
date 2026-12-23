import { useRef, useState, type ChangeEvent } from 'react';
import { Download, Upload } from 'lucide-react';
import { useAuth } from '../auth/AuthProvider';
import { useI18n } from '../i18n/I18nProvider';
import { GUEST_USER_ID } from '../lib/config';
import { toErrorMessage } from '../lib/errorMessage';
import { exportLibrary, importLibrary } from '../lib/libraryBackupStore';

interface Props {
  canExport: boolean;
  onImported: () => Promise<void>;
  onError: (message: string | null) => void;
}

/** Export and import buttons for the whole browser library. */
export default function LibraryBackup({ canExport, onImported, onError }: Props) {
  const { user } = useAuth();
  const { t } = useI18n();
  const inputRef = useRef<HTMLInputElement>(null);
  const [busy, setBusy] = useState(false);
  const [message, setMessage] = useState<string | null>(null);

  const run = async (action: () => Promise<void>) => {
    setBusy(true);
    setMessage(null);
    onError(null);
    try {
      await action();
    } catch (error) {
      onError(toErrorMessage(error));
    } finally {
      setBusy(false);
    }
  };

  const download = () =>
    run(async () => {
      const url = URL.createObjectURL(await exportLibrary());
      const anchor = document.createElement('a');
      anchor.href = url;
      anchor.download = `portalbyte-library-${new Date().toISOString().slice(0, 10)}.pblib`;
      document.body.appendChild(anchor);
      anchor.click();
      anchor.remove();
      // Large files can still be reading the URL right after the click.
      window.setTimeout(() => URL.revokeObjectURL(url), 60_000);
    });

  const upload = (event: ChangeEvent<HTMLInputElement>) => {
    const file = event.target.files?.[0];
    event.target.value = '';
    if (!file) return;
    void run(async () => {
      const { imported, skipped } = await importLibrary(file, user?.id ?? GUEST_USER_ID);
      await onImported();
      setMessage(t('libraryImported', { imported, skipped }));
    });
  };

  return (
    <div className="flex flex-wrap items-center justify-end gap-2" aria-busy={busy}>
      {message && (
        <p role="status" className="mr-auto text-sm text-slate-400">
          {message}
        </p>
      )}
      <button
        type="button"
        onClick={() => void download()}
        disabled={busy || !canExport}
        className="ec-button-secondary flex items-center gap-2 rounded-xl px-3 py-2 text-sm disabled:opacity-50"
      >
        <Download className="h-4 w-4" aria-hidden="true" />
        {t('exportLibrary')}
      </button>
      <button
        type="button"
        onClick={() => inputRef.current?.click()}
        disabled={busy}
        className="ec-button-secondary flex items-center gap-2 rounded-xl px-3 py-2 text-sm disabled:opacity-50"
      >
        <Upload className="h-4 w-4" aria-hidden="true" />
        {t('importLibrary')}
      </button>
      <input
        ref={inputRef}
        type="file"
        accept=".pblib"
        aria-label={t('importLibrary')}
        onChange={upload}
        className="hidden"
      />
    </div>
  );
}
