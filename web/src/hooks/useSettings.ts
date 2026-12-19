import { useCallback, useEffect, useState } from 'react';
import { useAuth } from '../auth/AuthProvider';
import { apiRequest } from '../lib/api';
import { GUEST_MODE } from '../lib/config';
import { SYSTEMS, type SystemId } from '../emulator/systems';
import type { Settings } from '../types';

const DEFAULTS: Settings = { key_bindings: {}, crt_filter: true, volume: 80 };
const GUEST_SETTINGS_KEY = 'emulators-collection:settings';

function readGuestSettings(): Settings {
  try {
    const raw = localStorage.getItem(GUEST_SETTINGS_KEY);
    if (raw) return { ...DEFAULTS, ...(JSON.parse(raw) as Partial<Settings>) };
  } catch (error) {
    console.warn('Could not read the local settings:', error);
  }
  return DEFAULTS;
}

export function useSettings() {
  const { user } = useAuth();
  const [settings, setSettings] = useState<Settings>(() =>
    GUEST_MODE ? readGuestSettings() : DEFAULTS,
  );
  const [loading, setLoading] = useState(!GUEST_MODE);

  useEffect(() => {
    if (!user || GUEST_MODE) {
      setLoading(false);
      return;
    }
    let active = true;
    void apiRequest<Settings>('account/settings')
      .then((data) => {
        if (active) setSettings({ ...DEFAULTS, ...data });
      })
      .catch((error: unknown) => {
        if (active) console.error('Could not load user settings:', error);
      })
      .finally(() => {
        if (active) setLoading(false);
      });

    return () => {
      active = false;
    };
  }, [user]);

  useEffect(() => {
    if (!GUEST_MODE) return;
    try {
      localStorage.setItem(GUEST_SETTINGS_KEY, JSON.stringify(settings));
    } catch (error) {
      console.warn('Could not save the local settings:', error);
    }
  }, [settings]);

  const update = useCallback(
    async (patch: Partial<Settings>): Promise<void> => {
      if (GUEST_MODE) {
        setSettings((previous) => ({ ...previous, ...patch }));
        return;
      }
      if (!user) return;

      const updated = await apiRequest<Settings>('account/settings', {
        method: 'PUT',
        body: JSON.stringify(patch),
      });
      setSettings({ ...DEFAULTS, ...updated });
    },
    [user],
  );

  const defaultsFor = useCallback(
    (system: SystemId): Record<string, string[]> =>
      Object.fromEntries(
        Object.entries(SYSTEMS[system].defaultBindings).map(([id, value]) => [
          id,
          Array.isArray(value) ? value : [value],
        ]),
      ),
    [],
  );

  const bindingsFor = useCallback(
    (system: SystemId): Record<string, string[]> => {
      const stored = settings.key_bindings[system] ?? {};
      const merged = { ...defaultsFor(system), ...stored };
      const used = new Set<string>();

      return Object.fromEntries(
        SYSTEMS[system].actions.map((action) => {
          const value = merged[action.id];
          const codes = value ? (Array.isArray(value) ? value : [value]) : [];
          const unique = codes.filter((code) => {
            if (!code || used.has(code)) return false;
            used.add(code);
            return true;
          });
          return [action.id, unique];
        }),
      );
    },
    [defaultsFor, settings.key_bindings],
  );

  return { settings, loading, update, bindingsFor, defaultsFor };
}
