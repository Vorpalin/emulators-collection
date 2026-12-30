import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import { setTimeout as delay } from 'node:timers/promises';
import { chromium } from 'playwright';

const port = Number(process.env.ORIGINS_PREVIEW_PORT ?? 4174);
const outputDir = process.env.ORIGINS_PREVIEW_DIR ?? 'dist';
const origin = `http://127.0.0.1:${port}`;
const viteCli = fileURLToPath(new URL('../node_modules/vite/bin/vite.js', import.meta.url));
const server = spawn(
  process.execPath,
  [
    viteCli,
    'preview',
    '--host',
    '127.0.0.1',
    '--port',
    String(port),
    '--strictPort',
    '--outDir',
    outputDir,
  ],
  { stdio: 'inherit' },
);

let browser;
try {
  let ready = false;
  for (let attempt = 0; attempt < 60; attempt += 1) {
    if (server.exitCode !== null) throw new Error('Vite preview exited before becoming ready.');
    try {
      const response = await fetch(`${origin}/origins.html`);
      if (response.ok) {
        ready = true;
        break;
      }
    } catch {
      // The preview server is still starting.
    }
    await delay(500);
  }
  assert.ok(ready, 'Origins preview should become available');

  browser = await chromium.launch({ headless: true });
  const page = await browser.newPage();
  const pageErrors = [];
  const consoleErrors = [];
  const failedRequests = [];
  const failedResponses = [];
  const wasmResponses = [];
  const originsWasmResponses = [];
  page.on('pageerror', (error) => pageErrors.push(error.message));
  page.on('console', (message) => {
    if (message.type() === 'error') consoleErrors.push(message.text());
  });
  page.on('requestfailed', (request) =>
    failedRequests.push(
      `${request.method()} ${request.url()}: ${request.failure()?.errorText ?? 'failed'}`,
    ),
  );
  page.on('response', (response) => {
    if (/\.wasm(?:$|\?)/.test(response.url())) wasmResponses.push(response);
    if (/\/origins(?:-[^/]*)?\.wasm(?:$|\?)/i.test(response.url())) {
      originsWasmResponses.push(response);
    }
    if (response.status() >= 400) failedResponses.push(`${response.status()} ${response.url()}`);
  });

  const response = await page.goto(`${origin}/origins.html`, { waitUntil: 'networkidle' });
  assert.equal(response?.status(), 200, 'Origins HTML entry should return HTTP 200');
  const canvas = page.locator('canvas[aria-label="PortalByte Origins"]');
  await canvas.waitFor({ state: 'visible' });
  const menu = page.locator('#menu');
  await menu.waitFor({ state: 'visible', timeout: 15_000 });
  assert.match(await menu.locator('h1').innerText(), /PortalByte Origins/i);
  const menuButtons = menu.locator('button');
  assert.ok(
    (await menuButtons.count()) >= 5,
    'title menu exposes save slots, archives and settings',
  );

  await menuButtons.first().click();
  try {
    await menu.waitFor({ state: 'hidden', timeout: 15_000 });
  } catch {
    throw new Error(
      `Origins did not leave the title menu. Menu: ${await menu.innerText()}; ` +
        `page errors: ${pageErrors.join(' | ')}; console errors: ${consoleErrors.join(' | ')}; ` +
        `failed requests: ${failedRequests.join(' | ')}; failed responses: ${failedResponses.join(' | ')}`,
    );
  }
  await page.waitForFunction(
    () => {
      const canvas = document.querySelector('canvas');
      if (!(canvas instanceof HTMLCanvasElement)) return false;
      const context = canvas.getContext('2d');
      if (!context) return false;
      const pixels = context.getImageData(0, 0, canvas.width, canvas.height).data;
      return pixels.some((value, index) => index % 4 === 3 && value > 0);
    },
    { timeout: 15_000 },
  );
  await page.locator('output').waitFor({ state: 'visible' });
  assert.ok((await page.locator('output').innerText()).trim().length > 0);

  // Exercise gameplay input, then verify the pause/resume menu can be opened.
  await page.keyboard.down('KeyD');
  await delay(180);
  await page.keyboard.up('KeyD');
  await page.keyboard.press('Space');
  await page.keyboard.press('Escape');
  await menu.waitFor({ state: 'visible', timeout: 5_000 });
  assert.match(await menu.locator('h1').innerText(), /pause/i);
  assert.deepEqual(pageErrors, [], 'Origins should not throw uncaught browser errors');
  assert.deepEqual(failedResponses, [], 'Origins should not request missing assets');
  assert.ok(originsWasmResponses.length > 0, 'Origins WASM binary should be requested');
  for (const wasm of wasmResponses) {
    assert.equal(wasm.status(), 200, 'Origins WASM binary should load successfully');
    assert.ok(
      Number(wasm.headers()['content-length'] ?? 1) > 0,
      'WASM response should not be empty',
    );
  }
} finally {
  await browser?.close();
  server.kill('SIGTERM');
}
