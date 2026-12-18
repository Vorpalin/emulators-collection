import { useEffect, useState, type Dispatch, type SetStateAction } from 'react';
import type { SystemId } from '../emulator/systems';

export interface DisplaySettings {
  scanlines: boolean;
  curvature: boolean;
  blur: boolean;
  integerScale: boolean;
  ratio: string;
  palette: string;
  deviceFrame: string;
  glow: boolean;
}

export const DEFAULT_DISPLAY: DisplaySettings = {
  scanlines: true,
  curvature: false,
  blur: false,
  integerScale: true,
  ratio: 'native',
  palette: 'native',
  deviceFrame: 'none',
  glow: true,
};

/** Keeps per-system display preferences in local storage. */
export function useDisplaySettings(system: SystemId | undefined): {
  display: DisplaySettings;
  setDisplay: Dispatch<SetStateAction<DisplaySettings>>;
} {
  const [display, setDisplay] = useState<DisplaySettings>(DEFAULT_DISPLAY);
  const [loadedFor, setLoadedFor] = useState<string | null>(null);
  const storageKey = system ? `emulators-display-settings:${system}` : null;

  useEffect(() => {
    if (!storageKey) return;
    setLoadedFor(null);
    try {
      const saved = localStorage.getItem(storageKey);
      setDisplay({ ...DEFAULT_DISPLAY, ...(saved ? JSON.parse(saved) : {}) });
    } catch {
      setDisplay(DEFAULT_DISPLAY);
    }
    setLoadedFor(storageKey);
  }, [storageKey]);

  useEffect(() => {
    if (!storageKey || loadedFor !== storageKey) return;
    try {
      localStorage.setItem(storageKey, JSON.stringify(display));
    } catch {
      // Keep the selected display preferences active for this session.
    }
  }, [display, storageKey, loadedFor]);

  return { display, setDisplay };
}
