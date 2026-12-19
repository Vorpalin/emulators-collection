import { useEffect, useState } from 'react';
import { useAuth } from '../auth/AuthProvider';
import { apiRequest } from '../lib/api';
import { GUEST_MODE } from '../lib/config';

type ProfileResponse = { profile: { username: string } | null };

/** Loads the authenticated user's profile from the Cloudflare account API. */
export function useProfile() {
  const { user } = useAuth();
  const [username, setUsername] = useState<string | null>(null);

  useEffect(() => {
    if (!user || GUEST_MODE) {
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
  }, [user]);

  return { username };
}
