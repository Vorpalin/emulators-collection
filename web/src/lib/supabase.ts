import { createClient } from '@supabase/supabase-js';
import { GUEST_MODE } from './config';

/**
 * The Supabase client.
 */
const url = import.meta.env.VITE_SUPABASE_URL as string | undefined;
const anonKey = import.meta.env.VITE_SUPABASE_ANON_KEY as string | undefined;

if (!GUEST_MODE && (!url || !anonKey)) {
  throw new Error(
    'Variables manquantes : copiez .env.example vers .env et renseignez ' +
      'VITE_SUPABASE_URL et VITE_SUPABASE_ANON_KEY.',
  );
}

// In guest mode the client is never used to reach the network: the placeholders
// only keep the module importable without any Supabase configuration.
export const supabase = createClient(
  url || 'http://localhost',
  anonKey || 'guest',
  GUEST_MODE
    ? { auth: { persistSession: false, autoRefreshToken: false, detectSessionInUrl: false } }
    : undefined,
);
