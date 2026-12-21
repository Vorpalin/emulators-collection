import assert from 'node:assert/strict';
import test from 'node:test';
import { NAVIGATE_FALLBACK_DENYLIST } from '../src/lib/pwaRoutes.ts';

test('API requests bypass the PWA SPA navigation fallback', () => {
  assert.ok(
    NAVIGATE_FALLBACK_DENYLIST.some((pattern) =>
      pattern.test('/api/auth/callback/google'),
    ),
  );
  assert.ok(
    NAVIGATE_FALLBACK_DENYLIST.some((pattern) => pattern.test('/api/account/settings')),
  );
});

test('MCP routes bypass the PWA SPA navigation fallback', () => {
  assert.ok(NAVIGATE_FALLBACK_DENYLIST.some((pattern) => pattern.test('/mcp')));
  assert.ok(
    NAVIGATE_FALLBACK_DENYLIST.some((pattern) => pattern.test('/mcp/oauth/authorize')),
  );
  assert.ok(!NAVIGATE_FALLBACK_DENYLIST.some((pattern) => pattern.test('/mcplayer')));
});

test('OAuth metadata routes bypass the PWA SPA navigation fallback', () => {
  assert.ok(
    NAVIGATE_FALLBACK_DENYLIST.some((pattern) =>
      pattern.test('/.well-known/oauth-protected-resource/mcp'),
    ),
  );
});
