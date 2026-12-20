import assert from 'node:assert/strict';
import test from 'node:test';
import { getSignedOAuthQuery } from '../src/lib/oauth.ts';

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
