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

  assert.match(page, /logo-horizontal-light\.svg/);
  assert.match(page, /logo-horizontal-transparent\.svg/);
  assert.match(page, /resolvedTheme/);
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

  assert.match(page, /logo-horizontal-light\.svg/);
  assert.match(page, /logo-horizontal-transparent\.svg/);
  assert.match(page, /resolvedTheme/);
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
  const themeSelectors = [
    ...layout.matchAll(
      /<select[\s\S]*?id="(?:mobile-)?theme-preference"[\s\S]*?className="([^"]+)"/g,
    ),
  ];

  assert.equal(themeSelectors.length, 2);
  for (const [, className] of themeSelectors) {
    assert.match(className, /ec-field/);
  }
});

test('application header controls use theme-aware design-system surfaces', async () => {
  const styles = await source('src/index.css');
  const topbarSelect = styles.match(/\.arcade-topbar select\s*\{[^}]*\}/);
  const lightTopbarSelect = styles.match(
    /html\[data-theme='light'\] \.arcade-topbar select\s*\{[^}]*\}/,
  );

  assert.ok(topbarSelect);
  assert.ok(lightTopbarSelect);
  assert.match(topbarSelect[0], /background-color: var\(--ec-surface\)/);
  assert.match(topbarSelect[0], /border-color: var\(--ec-border\)/);
  assert.match(lightTopbarSelect[0], /background-color: #fff/);
  assert.doesNotMatch(topbarSelect[0], /button|rgba\(20, 27, 44/);
});

test('light-theme active navigation keeps Arcade Amber as the primary accent', async () => {
  const styles = await source('src/index.css');
  const activeNavigation = styles.match(
    /html\[data-theme='light'\] \.arcade-topbar a\[aria-current='page'\][\s\S]*?\n\}/,
  );

  assert.ok(activeNavigation);
  assert.match(activeNavigation[0], /color: #8a4c0f/);
  assert.match(activeNavigation[0], /background: rgba\(154, 90, 19, 0\.12\)/);
  assert.doesNotMatch(activeNavigation[0], /#075985|#d7f0f7|14, 116, 144/);
});

test('header button hover states are not overridden by select surface rules', async () => {
  const styles = await source('src/index.css');
  const darkControls = styles.match(/\.arcade-topbar select\s*\{[^}]*\}/);
  const lightControls = styles.match(
    /html\[data-theme='light'\] \.arcade-topbar select\s*\{[^}]*\}/,
  );

  assert.ok(darkControls);
  assert.ok(lightControls);
  assert.doesNotMatch(darkControls[0], /button/);
  assert.doesNotMatch(lightControls[0], /button/);
});
