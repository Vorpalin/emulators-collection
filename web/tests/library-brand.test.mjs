import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { fileURLToPath } from 'node:url';
import { dirname, resolve } from 'node:path';
import test from 'node:test';

const root = resolve(dirname(fileURLToPath(import.meta.url)), '..');

async function source(path) {
  return readFile(resolve(root, path), 'utf8');
}

test('library search, sort, and system filters use shared controls', async () => {
  const page = await source('src/pages/LibraryPage.tsx');
  const css = await source('src/index.css');

  assert.match(page, /className="ec-field ec-field--search py-2\.5"/);
  assert.match(page, /aria-label=\{t\('clearSearch'\)\}/);
  assert.match(
    css,
    /\.ec-field--search::-webkit-search-cancel-button\s*\{[\s\S]*?display:\s*none;/,
  );
  assert.match(css, /\.ec-field--search::-ms-clear\s*\{\s*display:\s*none;/);
  assert.match(
    css,
    /\.ec-field--search\s*\{[\s\S]*?padding-left:\s*2\.5rem;[\s\S]*?padding-right:\s*2\.5rem;/,
  );
  assert.match(page, /className="ec-player-select max-w-none border-0 bg-transparent py-2\.5"/);
  assert.match(page, /ec-filter-chip/);
  assert.match(page, /aria-pressed=\{filter === 'all'\}/);
  assert.match(page, /aria-pressed=\{active\}/);
  assert.match(css, /\.ec-filter-chip:focus-visible/);
});

test('empty, filtered-empty, and loading library states remain distinct', async () => {
  const page = await source('src/pages/LibraryPage.tsx');
  const css = await source('src/index.css');

  assert.match(page, /games\.length > 0 && \([\s\S]*?expression="happy"[\s\S]*?pose="neutral"/);
  assert.match(page, /<RetroGhostMascot[\s\S]*?expression="curious"[\s\S]*?pose="exploring"/);
  assert.match(page, /t\('libraryWaiting'\)/);
  assert.match(page, /t\('noGamesFound'\)/);
  assert.match(page, /t\('resetFilters'\)/);
  assert.match(page, /role="status"[\s\S]*?aria-label=\{t\('loadingCollection'\)\}/);
  assert.match(page, /aria-busy=\{loading\}/);
  assert.match(css, /\.ec-library-empty/);
  assert.match(css, /\.ec-library-skeleton/);
  assert.match(css, /@media \(prefers-reduced-motion: reduce\)[\s\S]*?\.ec-library-skeleton/);
});

test('library errors and destructive actions have distinct accessible treatments', async () => {
  const page = await source('src/pages/LibraryPage.tsx');
  const css = await source('src/index.css');

  assert.match(page, /role="alert"[\s\S]*?ec-notice--error/);
  assert.match(page, /ec-button-danger/);
  assert.match(page, /ec-button-secondary/);
  assert.match(page, /ec-library-dialog/);
  assert.match(css, /\.ec-button-danger:focus-visible/);
  assert.match(css, /\.ec-library-dialog::backdrop/);
});
