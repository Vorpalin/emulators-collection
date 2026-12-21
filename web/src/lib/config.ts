/** Whether this build includes the account backend. Guest access is always available. */
export const ACCOUNTS_ENABLED = import.meta.env.VITE_GUEST_MODE !== 'true';

/** Stable local owner identifier for games created before sign-in. */
export const GUEST_USER_ID = 'guest';
