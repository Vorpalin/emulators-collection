import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import { setTimeout as delay } from 'node:timers/promises';
import { chromium } from 'playwright';

const origin = 'http://127.0.0.1:4173';
const viteCli = fileURLToPath(new URL('../node_modules/vite/bin/vite.js', import.meta.url));
const server = spawn(
  process.execPath,
  [viteCli, 'preview', '--host', '127.0.0.1', '--port', '4173', '--strictPort'],
  { stdio: 'inherit' },
);

let browser;

try {
  let ready = false;
  for (let attempt = 0; attempt < 40; attempt += 1) {
    if (server.exitCode !== null) throw new Error('Vite preview exited before becoming ready.');
    try {
      const response = await fetch(origin);
      if (response.ok) {
        ready = true;
        break;
      }
    } catch {
      // The preview server is still starting.
    }
    await delay(500);
  }
  assert.ok(ready, 'production preview should become available');

  browser = await chromium.launch({ headless: true });
  const page = await browser.newPage();
  const pageErrors = [];
  page.on('pageerror', (error) => pageErrors.push(error.message));

  const response = await page.goto(origin, { waitUntil: 'networkidle' });
  assert.equal(response?.status(), 200, 'application route should return HTTP 200');
  await page.locator('#root > *').first().waitFor({ state: 'visible', timeout: 10_000 });

  const rootText = await page.locator('#root').innerText();
  assert.ok(rootText.trim().length > 0, 'React application should render visible content');
  assert.deepEqual(pageErrors, [], 'application should not throw uncaught browser errors');
} finally {
  await browser?.close();
  server.kill('SIGTERM');
}
