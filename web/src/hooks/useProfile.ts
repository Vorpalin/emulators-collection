import { useEffect, useState } from 'react';
import { useAuth } from '../auth/AuthProvider';
import { apiRequest } from '../lib/api';

type ProfileResponse = { profile: { username: string } | null };

/** Loads the authenticated user's profile from the Cloudflare account API. */
export function useProfile() {
  const { user, guest } = useAuth();
  const [username, setUsername] = useState<string | null>(null);

  useEffect(() => {
    if (!user || guest) {
      setUsername(null);
      return;
    }

    let active = true;
    void apiRequest<ProfileResponse>('account/me')
      .then(({ profile }) => {
        if (active) setUsername(profile?.username ?? null);
      })
      .catch((error: unknown) => {
        if (!active) return;
        console.error('Could not load the user profile:', error);
        setUsername(null);
      });

    return () => {
      active = false;
    };
  }, [user, guest]);

  return { username };
}
