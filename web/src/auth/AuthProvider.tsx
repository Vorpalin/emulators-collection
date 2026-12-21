import { createContext, useCallback, useContext, useEffect, useState, type ReactNode } from 'react';
import { apiRequest } from '../lib/api';
import { ACCOUNTS_ENABLED } from '../lib/config';

export interface AuthUser {
  id: string;
  email: string;
  name?: string | null;
  image?: string | null;
}

interface AuthState {
  user: AuthUser | null;
  loading: boolean;
  guest: boolean;
  signOut: () => Promise<void>;
}

const AuthContext = createContext<AuthState | null>(null);
type SessionResponse = { user: AuthUser } | null;

/** Provides an optional Better Auth session; a missing session means guest access. */
export function AuthProvider({ children }: { children: ReactNode }) {
  const [user, setUser] = useState<AuthUser | null>(null);
  const [loading, setLoading] = useState(ACCOUNTS_ENABLED);

  useEffect(() => {
    if (!ACCOUNTS_ENABLED) {
      setLoading(false);
      return;
    }

    let active = true;
    void apiRequest<SessionResponse>('auth/get-session')
      .then((session) => {
        if (active) setUser(session?.user ?? null);
      })
      .catch((error: unknown) => {
        console.error('Could not restore the authentication session:', error);
        if (active) setUser(null);
      })
      .finally(() => {
        if (active) setLoading(false);
      });

    return () => {
      active = false;
    };
  }, []);

  const signOut = useCallback(async () => {
    if (!ACCOUNTS_ENABLED || !user) return;
    await apiRequest('auth/sign-out', { method: 'POST' });
    setUser(null);
  }, [user]);

  const value: AuthState = { user, loading, guest: !user, signOut };
  return <AuthContext.Provider value={value}>{children}</AuthContext.Provider>;
}

/** Hook to access the optional Better Auth user and sign-out action. */
export function useAuth(): AuthState {
  const context = useContext(AuthContext);
  if (!context) throw new Error('useAuth needs to be used within <AuthProvider>');
  return context;
}
