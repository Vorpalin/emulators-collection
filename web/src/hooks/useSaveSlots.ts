import { useCallback, useEffect, useState } from 'react';
import {
  deleteSaveState,
  listSaveStates,
  putSaveState,
  type SaveStateRecord,
} from '../lib/saveStateStore';

interface SaveSlotMessages {
  saveSlotSaved: string;
  loadSlotLoaded: string;
  deleteSlotDone: string;
  saveStateLoadFailed: string;
}

interface UseSaveSlotsOptions {
  gameId?: string;
  getState: () => string | null;
  getThumbnail: () => string | null;
  restoreState: (data: string) => boolean;
  onStateRestored: () => void;
  setBusy: (busy: boolean) => void;
  setError: (error: string | null) => void;
  setMessage: (message: string | null) => void;
  messages: SaveSlotMessages;
}

/** Manages a game's local save-state slots and their CRUD/load operations. */
export function useSaveSlots({
  gameId,
  getState,
  getThumbnail,
  restoreState,
  onStateRestored,
  setBusy,
  setError,
  setMessage,
  messages,
}: UseSaveSlotsOptions) {
  const [saveSlots, setSaveSlots] = useState<SaveStateRecord[]>([]);
  const [selectedSaveSlot, setSelectedSaveSlot] = useState('');
  const [saveDialog, setSaveDialog] = useState<'manage' | 'create' | 'delete' | null>(null);
  const [newSlotName, setNewSlotName] = useState('');

  const refreshSlots = useCallback(async () => {
    if (!gameId) {
      setSaveSlots([]);
      setSelectedSaveSlot('');
      return [];
    }
    const slots = await listSaveStates(gameId);
    setSaveSlots(slots);
    setSelectedSaveSlot((current) =>
      slots.some((slot) => slot.slotId === current) ? current : (slots[0]?.slotId ?? ''),
    );
    return slots;
  }, [gameId]);

  useEffect(() => {
    let cancelled = false;
    if (!gameId) {
      setSaveSlots([]);
      setSelectedSaveSlot('');
      return;
    }
    listSaveStates(gameId)
      .then((slots) => {
        if (cancelled) return;
        setSaveSlots(slots);
        setSelectedSaveSlot((current) =>
          slots.some((slot) => slot.slotId === current) ? current : (slots[0]?.slotId ?? ''),
        );
      })
      .catch((error: unknown) => {
        if (!cancelled) setError(error instanceof Error ? error.message : String(error));
      });
    return () => {
      cancelled = true;
    };
  }, [gameId, setError]);

  const saveToSlot = useCallback(async () => {
    const data = getState();
    if (!gameId || !data) return;
    setBusy(true);
    setError(null);
    try {
      const existing = saveSlots.find((slot) => slot.slotId === selectedSaveSlot);
      const slotId = existing?.slotId ?? crypto.randomUUID();
      const name = existing?.name ?? `Slot ${saveSlots.length + 1}`;
      await putSaveState(gameId, slotId, name, data, getThumbnail());
      await refreshSlots();
      setSelectedSaveSlot(slotId);
      setMessage(messages.saveSlotSaved);
    } catch (error) {
      setError(error instanceof Error ? error.message : String(error));
    } finally {
      setBusy(false);
    }
  }, [
    gameId,
    getState,
    getThumbnail,
    messages.saveSlotSaved,
    refreshSlots,
    saveSlots,
    selectedSaveSlot,
    setBusy,
    setError,
    setMessage,
  ]);

  const createSaveSlot = useCallback(async () => {
    const data = getState();
    const name = newSlotName.trim();
    if (!gameId || !data || !name) return;
    setBusy(true);
    setError(null);
    try {
      const slotId = crypto.randomUUID();
      await putSaveState(gameId, slotId, name, data, getThumbnail());
      await refreshSlots();
      setSelectedSaveSlot(slotId);
      setMessage(messages.saveSlotSaved);
      setSaveDialog(null);
      setNewSlotName('');
    } catch (error) {
      setError(error instanceof Error ? error.message : String(error));
    } finally {
      setBusy(false);
    }
  }, [
    gameId,
    getState,
    getThumbnail,
    messages.saveSlotSaved,
    newSlotName,
    refreshSlots,
    setBusy,
    setError,
    setMessage,
  ]);

  const loadFromSlot = useCallback(() => {
    const slot = saveSlots.find((item) => item.slotId === selectedSaveSlot);
    if (!slot) return;
    try {
      if (!restoreState(slot.data)) throw new Error(messages.saveStateLoadFailed);
      onStateRestored();
      setMessage(messages.loadSlotLoaded);
    } catch (error) {
      onStateRestored();
      setError(error instanceof Error ? error.message : String(error));
    }
  }, [
    messages.loadSlotLoaded,
    messages.saveStateLoadFailed,
    onStateRestored,
    restoreState,
    saveSlots,
    selectedSaveSlot,
    setError,
    setMessage,
  ]);

  const removeSaveSlot = useCallback(async () => {
    if (
      !gameId ||
      !selectedSaveSlot ||
      !saveSlots.some((slot) => slot.slotId === selectedSaveSlot)
    ) {
      return;
    }
    try {
      await deleteSaveState(gameId, selectedSaveSlot);
      const slots = await listSaveStates(gameId);
      setSaveSlots(slots);
      setSelectedSaveSlot(slots[0]?.slotId ?? '');
      setMessage(messages.deleteSlotDone);
      setSaveDialog(null);
    } catch (error) {
      setError(error instanceof Error ? error.message : String(error));
    }
  }, [gameId, messages.deleteSlotDone, saveSlots, selectedSaveSlot, setError, setMessage]);

  return {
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
  };
}
