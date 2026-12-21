import assert from 'node:assert/strict';
import test from 'node:test';
import { displayClientName, getRedirectHost, getSignedOAuthQuery } from '../src/lib/oauth.ts';

test('keeps only the OAuth parameters covered by Better Auth signed query metadata', () => {
  const result = getSignedOAuthQuery(
    '?client_id=client-123&scope=openid%20portalbyte%3Asessions%3Aread&sig=signed-value&ba_param=client_id&ba_param=scope&utm_source=ignored',
  );
  const params = new URLSearchParams(result);

  assert.equal(params.get('sig'), 'signed-value');
  assert.equal(params.get('client_id'), 'client-123');
  assert.equal(params.get('scope'), 'openid portalbyte:sessions:read');
  assert.equal(params.has('utm_source'), false);
});

test('returns undefined when the page URL has no signed OAuth continuation', () => {
  assert.equal(getSignedOAuthQuery('?utm_source=portalbyte'), undefined);
});

test('shows only the host of an http(s) redirect target', () => {
  assert.equal(
    getRedirectHost('?redirect_uri=https%3A%2F%2Fclaude.ai%2Fapi%2Fmcp%2Fauth_callback'),
    'claude.ai',
  );
  assert.equal(
    getRedirectHost('?redirect_uri=http%3A%2F%2Flocalhost%3A6274%2Foauth%2Fcallback'),
    'localhost:6274',
  );
  assert.equal(getRedirectHost('?redirect_uri=javascript%3Aalert(1)'), undefined);
  assert.equal(getRedirectHost('?redirect_uri=myapp%3A%2F%2Fcallback'), undefined);
  assert.equal(getRedirectHost('?redirect_uri=not-a-url'), undefined);
  assert.equal(getRedirectHost('?client_id=x'), undefined);
});

test('normalizes and bounds untrusted client names', () => {
  assert.equal(displayClientName({ client_name: '  Claude \n  Code ' }), 'Claude Code');
  assert.equal(displayClientName({ client_name: 'x'.repeat(200) })?.length, 80);
  assert.equal(displayClientName({ client_name: '   ' }), undefined);
  assert.equal(displayClientName(undefined), undefined);
});
