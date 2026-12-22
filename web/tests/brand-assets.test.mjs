import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { fileURLToPath } from 'node:url';
import { dirname, resolve } from 'node:path';
import test from 'node:test';

const root = resolve(dirname(fileURLToPath(import.meta.url)), '..');

async function source(path) {
  return readFile(resolve(root, path), 'utf8');
}

test('transparent logo lockups have no canvas background and preserve the signature', async () => {
  const horizontal = await source('public/brand/logo-horizontal-transparent.svg');
  const stacked = await source('public/brand/logo-stacked-transparent.svg');

  assert.doesNotMatch(horizontal, /<rect width="1000" height="260"[^>]*fill="#171A2B"/);
  assert.doesNotMatch(stacked, /<rect width="520" height="560"[^>]*fill="#171A2B"/);
  assert.match(horizontal, /Play the classics\. Relive the experience\./);
  assert.match(stacked, /Play the classics\./);
  assert.match(stacked, /Relive the experience\./);
});

test('transparent symbol variants preserve the mark without a full-canvas tile', async () => {
  const symbol = await source('public/brand/symbol-transparent.svg');
  const monochrome = await source('public/brand/symbol-monochrome-transparent.svg');

  assert.doesNotMatch(symbol, /<rect width="256" height="256"[^>]*fill="#171A2B"/);
  assert.doesNotMatch(monochrome, /<rect width="256" height="256"[^>]*fill="#171A2B"/);
  assert.match(symbol, /fill="#F0A44B"/);
  assert.match(monochrome, /fill="#E9E0CC"/);
});

test('light-surface transparent lockup uses dark wordmark and signature', async () => {
  const logo = await source('public/brand/logo-horizontal-light.svg');

  assert.doesNotMatch(logo, /<rect width="1000" height="260"/);
  assert.match(logo, /<tspan fill="#171A2B">Portal<\/tspan><tspan fill="#9A5A13">Byte<\/tspan>/);
  assert.match(logo, /fill="#171A2B" font-family="Inter/);
  assert.match(logo, /x="48" y="48" width="160" height="142" rx="25" fill="#171A2B"/);
});

test('application and authentication use the transparent horizontal lockup', async () => {
  const layout = await source('src/components/Layout.tsx');
  const login = await source('src/pages/LoginPage.tsx');

  for (const page of [layout, login]) {
    assert.match(page, /logo-horizontal-light\.svg/);
    assert.match(page, /logo-horizontal-transparent\.svg/);
    assert.match(page, /resolvedTheme/);
    assert.doesNotMatch(page, /brand\/logo-horizontal\.svg/);
  }
});

test('platform metadata points to raster-compatible Apple and social preview exports', async () => {
  const html = await source('index.html');
  const pwa = await source('vite-pwa.ts');

  assert.match(html, /apple-touch-icon\.png/);
  assert.match(html, /og-image\.png/);
  assert.match(html, /og:image:type" content="image\/png"/);
  assert.match(html, /og:image:secure_url[\s\S]*?og-image\.png/);
  assert.match(html, /twitter:image[\s\S]*?og-image\.png/);
  assert.match(html, /twitter:image:alt/);
  // Apple touch icons are linked from index.html and precached as an asset;
  // the PWA manifest uses its dedicated any-purpose and maskable exports.
  assert.match(pwa, /'icons\/apple-touch-icon\.png'/);
  assert.match(pwa, /src: 'icons\/pwa-192x192\.png'[\s\S]*?sizes: '192x192'[\s\S]*?purpose: 'any'/);
  assert.match(pwa, /src: 'icons\/pwa-512x512\.png'[\s\S]*?sizes: '512x512'[\s\S]*?purpose: 'any'/);
  assert.match(
    pwa,
    /src: 'icons\/pwa-maskable-512x512\.png'[\s\S]*?sizes: '512x512'[\s\S]*?purpose: 'maskable'/,
  );
  assert.match(pwa, /og-image\.png/);
});

test('PortalByte PWA and splash PNG exports have their documented dimensions', async () => {
  const assets = [
    ['icons/icon.png', 1024, 1024],
    ['icons/pwa-192x192.png', 192, 192],
    ['icons/pwa-512x512.png', 512, 512],
    ['icons/pwa-maskable-512x512.png', 512, 512],
    ['icons/splash.png', 1024, 1024],
    ['icons/splash-dark.png', 1024, 1024],
  ];

  for (const [path, width, height] of assets) {
    const image = await readFile(resolve(root, 'public', path));
    assert.equal(image.toString('hex', 0, 8), '89504e470d0a1a0a', `${path} is a PNG`);
    assert.equal(image.readUInt32BE(16), width, `${path} has the expected width`);
    assert.equal(image.readUInt32BE(20), height, `${path} has the expected height`);
  }
});

test('Apple touch icon and social preview PNGs have their documented dimensions', async () => {
  const apple = await readFile(resolve(root, 'public/icons/apple-touch-icon.png'));
  const social = await readFile(resolve(root, 'public/og-image.png'));

  for (const [name, image, width, height] of [
    ['Apple touch icon', apple, 180, 180],
    ['social preview', social, 1200, 630],
  ]) {
    assert.equal(image.toString('hex', 0, 8), '89504e470d0a1a0a', `${name} is a PNG`);
    assert.equal(image.readUInt32BE(16), width, `${name} has the expected width`);
    assert.equal(image.readUInt32BE(20), height, `${name} has the expected height`);
  }
});
