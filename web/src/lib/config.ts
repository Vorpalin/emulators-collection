/**
 * Guest mode: the site is served without a login screen and without an account backend.
 *
 * Enabled at build time with `VITE_GUEST_MODE=true`. ROMs, game metadata and
 * battery saves already live in this browser's IndexedDB, so the only things
 * that change are authentication (replaced by a fixed guest user) and the user
 * settings (kept in localStorage locally in localStorage).
 */
export const GUEST_MODE = import.meta.env.VITE_GUEST_MODE === 'true';

/** Identifier used as owner of the games created while in guest mode. */
export const GUEST_USER_ID = 'guest';
