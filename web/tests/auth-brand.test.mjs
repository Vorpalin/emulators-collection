import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { fileURLToPath } from 'node:url';
import { dirname, resolve } from 'node:path';
import test from 'node:test';

const root = resolve(dirname(fileURLToPath(import.meta.url)), '..');

async function source(path) {
  return readFile(resolve(root, path), 'utf8');
}

test('login screen uses the approved logo, mascot, and responsive brand layout', async () => {
  const page = await source('src/pages/LoginPage.tsx');

  assert.match(page, /brand\/logo-horizontal\.svg/);
  assert.match(page, /<RetroGhostMascot/);
  assert.match(page, /variant="companion"/);
  assert.match(
    page,
    /expression=\{\s*mode === 'forgot' \? 'focused' : mode === 'signup' \? 'happy' : 'curious'\s*\}/,
  );
  assert.match(page, /flex-col items-center justify-center[\s\S]*?lg:flex-row/);
  assert.match(page, /ec-panel w-full max-w-sm/);
});

test('password reset screen shares the authentication branding and contextual mascot states', async () => {
  const page = await source('src/pages/ResetPasswordPage.tsx');

  assert.match(page, /brand\/logo-horizontal\.svg/);
  assert.match(page, /<RetroGhostMascot/);
  assert.match(
    page,
    /expression=\{\s*done \? 'happy' : linkValid === false \? 'sad' : linkValid \? 'focused' : 'curious'\s*\}/,
  );
  assert.match(page, /ec-button-primary/);
  assert.match(page, /ec-icon-button/);
  assert.match(page, /ec-notice--error/);
  assert.doesNotMatch(page, /from-cyan-|from-purple-|<Cpu/);
});


test('desktop and mobile theme selectors share the same semantic field primitive', async () => {
  const layout = await source('src/components/Layout.tsx');
  const themeSelectors = [...layout.matchAll(/<select[\\s\\S]*?id="(?:mobile-)?theme-preference"[\\s\\S]*?className="([^"]+)"/g)];

  assert.equal(themeSelectors.length, 2);
  for (const [, className] of themeSelectors) {
    assert.match(className, /ec-field/);
  }
});
