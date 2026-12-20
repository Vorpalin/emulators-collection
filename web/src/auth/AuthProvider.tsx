import { createContext, useCallback, useContext, useEffect, useState, type ReactNode } from 'react';
import { apiRequest } from '../lib/api';
import { GUEST_MODE, GUEST_USER_ID } from '../lib/config';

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

const GUEST_USER: AuthUser = {
  id: GUEST_USER_ID,
  email: '',
  name: 'Guest',
};

const AuthContext = createContext<AuthState | null>(null);

type SessionResponse = { user: AuthUser } | null;

/** Provides the Better Auth session to the application. */
export function AuthProvider({ children }: { children: ReactNode }) {
  const [user, setUser] = useState<AuthUser | null>(GUEST_MODE ? GUEST_USER : null);
  const [loading, setLoading] = useState(!GUEST_MODE);

  useEffect(() => {
    if (GUEST_MODE) return;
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
    if (GUEST_MODE) return;
    await apiRequest('auth/sign-out', { method: 'POST' });
    setUser(null);
  }, []);

  const value: AuthState = {
    user: GUEST_MODE ? GUEST_USER : user,
    loading,
    guest: GUEST_MODE,
    signOut,
  };

  return <AuthContext.Provider value={value}>{children}</AuthContext.Provider>;
}

/** Hook to access the current Better Auth user and sign-out action. */
export function useAuth(): AuthState {
  const context = useContext(AuthContext);
  if (!context) throw new Error('useAuth needs to be used within <AuthProvider>');
  return context;
}
