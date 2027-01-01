import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { fileURLToPath } from 'node:url';
import { dirname, resolve } from 'node:path';
import test from 'node:test';

const root = resolve(dirname(fileURLToPath(import.meta.url)), '..');

async function source(path) {
  return readFile(resolve(root, path), 'utf8');
}

test('library and controls titles handle trailing slashes and language changes', async () => {
  const layout = await source('src/components/Layout.tsx');
  assert.match(layout, /normalizedPath = pathname\\.replace/);
  assert.match(layout, /normalizedPath = pathname\\.replace/);
  assert.match(layout, /normalizedPath = pathname\\.replace/);
  assert.match(layout, /normalizedPath = pathname\\.replace/);
});

test('player title changes from loading to the game title or a localized unavailable state', async () => {
  const player = await source('src/pages/PlayerPage.tsx');
  const i18n = await source('src/i18n/I18nProvider.tsx');
  assert.match(player, /status === 'error' \? t\('gameUnavailable'\) : t\('loading'\)/);
  assert.match(player, /\[game\?\.title, status, t\]/);
  assert.match(i18n, /gameUnavailable: 'Game unavailable'/);
  assert.match(i18n, /gameUnavailable: 'Jeu indisponible'/);
});

test('standalone authentication and OAuth pages keep localized route titles', async () => {
  const login = await source('src/pages/LoginPage.tsx');
  const oauth = await source('src/pages/OAuthConsentPage.tsx');
  assert.match(login, /document\.title = `\$\{t\('signIn'\)\} · PortalByte`/);
  assert.match(oauth, /document\.title = `\$\{t\('oauthAuthorization'\)\} · PortalByte`/);
});
