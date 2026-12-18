import { useCallback, useEffect, useState } from 'react';
import { useAuth } from '../auth/AuthProvider';
import { GUEST_MODE } from '../lib/config';
import { SYSTEMS, type SystemId } from '../emulator/systems';
import type { Settings } from '../types';

const DEFAULTS: Settings = { key_bindings: {}, crt_filter: true, volume: 80 };

/** localStorage key holding the settings when running in guest mode. */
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

/**
 * A custom React hook for managing the user's settings.
 * Settings are stored in Supabase, or in localStorage when the site runs in guest mode.
 * @returns An object containing the user's settings, a loading state, an update function, and functions to get default and current key bindings for a given system.
 */
export function useSettings() {
  const { user } = useAuth();
  const [settings, setSettings] = useState<Settings>(() =>
    GUEST_MODE ? readGuestSettings() : DEFAULTS,
  );
  const [loading, setLoading] = useState(!GUEST_MODE);

  useEffect(() => {
    if (!user || GUEST_MODE) return;
    let cancelled = false;
    void import('../lib/supabase')
      .then(({ supabase }) =>
        supabase
          .from('user_settings')
          .select('key_bindings, crt_filter, volume')
          .maybeSingle(),
      )
      .then(({ data }) => {
        if (cancelled) return;
        if (data) setSettings({ ...DEFAULTS, ...(data as Settings) });
        setLoading(false);
      })
      .catch((error: unknown) => {
        if (cancelled) return;
        console.error('Could not load user settings:', error);
        setLoading(false);
      });
    return () => {
      cancelled = true;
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
        setSettings((prev) => ({ ...prev, ...patch }));
        return;
      }
      if (!user) return;

      const { supabase } = await import('../lib/supabase');
      const { error } = await supabase.from('user_settings').upsert({
        user_id: user.id,
        ...patch,
        updated_at: new Date().toISOString(),
      });
      if (error) throw new Error(error.message);
      setSettings((prev) => ({ ...prev, ...patch }));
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

      // Keep the first action assigned to a physical key. This also sanitizes
      // legacy settings that may contain duplicates from older default layouts.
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
