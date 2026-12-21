import { useCallback, useEffect, useState } from 'react';
import { useAuth } from '../auth/AuthProvider';
import { apiRequest } from '../lib/api';
import { ACCOUNTS_ENABLED } from '../lib/config';
import { SYSTEMS, type SystemId } from '../emulator/systems';
import type { Settings } from '../types';

const DEFAULTS: Settings = { key_bindings: {}, crt_filter: true, volume: 80 };
const GUEST_SETTINGS_KEY = 'emulators-collection:settings';

type RemoteSettings = Settings & { updated_at?: string };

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
  const { user, guest, loading: authLoading } = useAuth();
  const [settings, setSettings] = useState<Settings>(readGuestSettings);
  const [loading, setLoading] = useState(ACCOUNTS_ENABLED);

  useEffect(() => {
    if (authLoading) return;

    if (!ACCOUNTS_ENABLED || guest || !user) {
      setSettings(readGuestSettings());
      setLoading(false);
      return;
    }

    let active = true;
    setLoading(true);
    const localSettings = readGuestSettings();

    void apiRequest<RemoteSettings>('account/settings')
      .then(async (data) => {
        if (!active) return;
        if (!data.updated_at) {
          // No server row exists yet: migrate the guest's local preferences once.
          const migrated = await apiRequest<Settings>('account/settings', {
            method: 'PUT',
            body: JSON.stringify(localSettings),
          });
          if (active) setSettings({ ...DEFAULTS, ...migrated });
          return;
        }
        setSettings({ ...DEFAULTS, ...data });
      })
      .catch((error: unknown) => {
        if (active) {
          console.error('Could not load or migrate user settings:', error);
          // Keep the local copy available if the account API is temporarily unavailable.
          setSettings(localSettings);
        }
      })
      .finally(() => {
        if (active) setLoading(false);
      });

    return () => {
      active = false;
    };
  }, [authLoading, guest, user?.id]);

  useEffect(() => {
    if (!guest) return;
    try {
      localStorage.setItem(GUEST_SETTINGS_KEY, JSON.stringify(settings));
    } catch (error) {
      console.warn('Could not save the local settings:', error);
    }
  }, [guest, settings]);

  const update = useCallback(
    async (patch: Partial<Settings>): Promise<void> => {
      if (guest || !user) {
        setSettings((previous) => ({ ...previous, ...patch }));
        return;
      }
      const updated = await apiRequest<Settings>('account/settings', {
        method: 'PUT',
        body: JSON.stringify(patch),
      });
      setSettings({ ...DEFAULTS, ...updated });
    },
    [guest, user],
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
