/** Backend routes must never be answered by the offline SPA navigation fallback. */
export const NAVIGATE_FALLBACK_DENYLIST = [
  /^\/api\//,
  /^\/mcp(?:\/|$)/,
  /^\/\.well-known\//,
];
