import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { fileURLToPath } from 'node:url';
import { dirname, resolve } from 'node:path';
import test from 'node:test';

const root = resolve(dirname(fileURLToPath(import.meta.url)), '..');

test('shared action buttons use semantic theme tokens and consistent interaction states', async () => {
  const css = await readFile(resolve(root, 'src/index.css'), 'utf8');

  assert.match(css, /--ec-primary:\s*#f0a44b/);
  assert.match(css, /--ec-primary:\s*#9a5a13/);
  assert.match(css, /--ec-danger:\s*#be123c/);
  assert.match(css, /--ec-danger-hover:\s*#9f1239/);
  assert.match(css, /\.ec-button-primary:hover:not\(:disabled\)/);
  assert.match(css, /\.ec-button-primary:disabled/);
  assert.match(css, /\.ec-button-secondary:active:not\(:disabled\)/);
  assert.match(css, /\.ec-button-secondary:disabled/);
  assert.match(css, /\.ec-button-danger:hover:not\(:disabled\)/);
  assert.match(css, /\.ec-button-danger:active:not\(:disabled\)/);
  assert.match(css, /\.ec-button-danger:disabled/);
  assert.match(css, /\.ec-button-secondary:focus-visible/);
  assert.match(css, /\.ec-button-danger:focus-visible/);
  assert.equal(css.includes('article[data-arcade-system] a.ec-button-primary'), false);
});
