import { useEffect, useRef } from 'react';
import SaveSlotList from './SaveSlotList';
import type { useSaveSlots } from '../../hooks/useSaveSlots';
import { useI18n } from '../../i18n/I18nProvider';

interface Props {
  slots: ReturnType<typeof useSaveSlots>;
  stateLoading: boolean;
  onNewSlot: () => void;
}

/** Modal used to browse, create and delete save slots. */
export default function SaveSlotDialog({ slots, stateLoading, onNewSlot }: Props) {
  const { t } = useI18n();
  const saveDialogRef = useRef<HTMLDialogElement>(null);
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
  } = slots;

  useEffect(() => {
    const dialog = saveDialogRef.current;
    if (!dialog) return;
    if (saveDialog && !dialog.open) dialog.showModal();
    if (!saveDialog && dialog.open) dialog.close();
  }, [saveDialog]);

  return (
    <dialog
      ref={saveDialogRef}
      aria-labelledby="save-slot-dialog-title"
      onCancel={() => setSaveDialog(null)}
      onClose={() => setSaveDialog(null)}
      className="ec-player-dialog"
    >
      {saveDialog === 'manage' ? (
        <div className="space-y-4 p-5">
          <h2 id="save-slot-dialog-title" className="text-lg font-semibold">
            {t('saveStates')}
          </h2>
          <SaveSlotList
            slots={saveSlots}
            selected={selectedSaveSlot}
            onSelect={setSelectedSaveSlot}
          />
          <div className="flex flex-wrap justify-end gap-2">
            <button
              type="button"
              className="ec-button-secondary mr-auto rounded-xl px-3 py-2 text-sm"
              onClick={() => setSaveDialog(null)}
            >
              {t('dismiss')}
            </button>
            <button
              type="button"
              disabled={!selectedSaveSlot || stateLoading}
              className="ec-button-danger rounded-xl px-3 py-2 text-sm font-medium disabled:opacity-50"
              onClick={() => setSaveDialog('delete')}
            >
              {t('deleteSlot')}
            </button>
            <button
              type="button"
              disabled={stateLoading}
              className="ec-button-secondary rounded-xl px-3 py-2 text-sm disabled:opacity-50"
              onClick={onNewSlot}
            >
              {t('newSaveSlot')}
            </button>
            <button
              type="button"
              disabled={!selectedSaveSlot || stateLoading}
              className="ec-button-secondary rounded-xl px-3 py-2 text-sm disabled:opacity-50"
              onClick={() => void saveToSlot()}
            >
              {t('saveSlot')}
            </button>
            <button
              type="button"
              disabled={!selectedSaveSlot || stateLoading}
              className="ec-button-primary px-3 py-2 text-sm disabled:opacity-50"
              onClick={() => {
                loadFromSlot();
                setSaveDialog(null);
              }}
            >
              {t('loadSlot')}
            </button>
          </div>
        </div>
      ) : saveDialog === 'create' ? (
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
  );
}
