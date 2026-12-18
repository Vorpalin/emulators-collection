import { createContext, useContext, useEffect, useState, type ReactNode } from 'react';
import type { Session, User } from '@supabase/supabase-js';
import { GUEST_MODE, GUEST_USER_ID } from '../lib/config';

/**
 * AuthState interface defines the shape of the authentication state.
 * @property user - The current user, or null if not authenticated.
 * @property loading - Whether the authentication state is being loaded.
 * @property guest - Whether the site runs in guest mode (no login required).
 * @property signOut - A function to sign out the current user.
 */
interface AuthState {
  /** The current user, or null if not authenticated. */
  user: User | null;
  /** Whether the authentication state is being loaded. */
  loading: boolean;
  /** Whether the site runs in guest mode (no login required). */
  guest: boolean;
  /** A function to sign out the current user. */
  signOut: () => Promise<void>;
}

/** The fixed user used when the site is built in guest mode. */
const GUEST_USER = {
  id: GUEST_USER_ID,
  aud: 'guest',
  app_metadata: {},
  user_metadata: {},
  created_at: new Date(0).toISOString(),
} as User;

const AuthContext = createContext<AuthState | null>(null);

/**
 * Provides authentication context to its children.
 * @param children The children to render within the authentication context.
 * @returns The authentication context provider.
 */
export function AuthProvider({ children }: { children: ReactNode }) {
  const [session, setSession] = useState<Session | null>(null);
  const [loading, setLoading] = useState(!GUEST_MODE);

  useEffect(() => {
    if (GUEST_MODE) return;
    let active = true;
    let unsubscribe: (() => void) | undefined;

    void import('../lib/supabase')
      .then(({ supabase }) => {
        if (!active) return;

        void supabase.auth
          .getSession()
          .then(({ data }) => {
            if (active) setSession(data.session);
          })
          .catch((err) => {
            console.error('Could not read the session:', err);
            if (active) setSession(null);
          })
          .finally(() => {
            if (active) setLoading(false);
          });

        const { data } = supabase.auth.onAuthStateChange((_event, next) => {
          if (!active) return;
          setSession(next);
          setLoading(false);
        });
        unsubscribe = () => data.subscription.unsubscribe();
      })
      .catch((err) => {
        console.error('Could not initialize authentication:', err);
        if (active) setLoading(false);
      });

    return () => {
      active = false;
      unsubscribe?.();
    };
  }, []);

  const value: AuthState = {
    user: GUEST_MODE ? GUEST_USER : (session?.user ?? null),
    loading,
    guest: GUEST_MODE,
    signOut: async () => {
      if (GUEST_MODE) return;
      const { supabase } = await import('../lib/supabase');
      await supabase.auth.signOut();
    },
  };
  return <AuthContext.Provider value={value}>{children}</AuthContext.Provider>;
}

/**
 * Hook to access the authentication state.
 * @returns The current authentication state.
 */
export function useAuth(): AuthState {
  const ctx = useContext(AuthContext);
  if (!ctx) throw new Error('useAuth needs to be used within <AuthProvider>');
  return ctx;
}
