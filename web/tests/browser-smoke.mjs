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

  // The approved full lockup belongs in the desktop header; compact branding
  // takes its place on narrow screens without duplicating accessible names.
  const desktopLogo = page.locator('header img[src*="logo-horizontal-"]');
  const compactLogo = page.locator('header img[src*="favicon.svg"]');
  await desktopLogo.evaluate((image) => image.decode());
  await compactLogo.evaluate((image) => image.decode());
  assert.equal(await desktopLogo.evaluate((image) => image.naturalWidth), 1000);
  assert.equal(await compactLogo.evaluate((image) => image.naturalWidth), 64);
  const themeToggle = page.locator('#theme-toggle');
  const initialTheme = await page.locator('html').getAttribute('data-theme');
  assert.equal(
    await themeToggle
      .locator('svg')
      .getAttribute('class')
      .then((value) => value?.includes(initialTheme === 'dark' ? 'lucide-moon' : 'lucide-sun')),
    true,
    'theme icon should represent the active appearance',
  );
  await themeToggle.click();
  const toggledTheme = initialTheme === 'dark' ? 'light' : 'dark';
  assert.equal(await page.locator('html').getAttribute('data-theme'), toggledTheme);
  assert.equal(
    await themeToggle
      .locator('svg')
      .getAttribute('class')
      .then((value) => value?.includes(toggledTheme === 'dark' ? 'lucide-moon' : 'lucide-sun')),
    true,
    'theme icon should update with the active appearance',
  );
  assert.match(
    await desktopLogo.getAttribute('src'),
    toggledTheme === 'dark' ? /logo-horizontal-transparent\.svg/ : /logo-horizontal-light\.svg/,
  );
  await themeToggle.click();
  assert.equal(await page.locator('html').getAttribute('data-theme'), initialTheme);
  const languageButton = page.locator('#language-preference');
  await languageButton.click();
  const languageMenu = page.locator('#language-preference-menu');
  await languageMenu.waitFor({ state: 'visible' });
  const languageOptions = languageMenu.getByRole('menuitemradio');
  assert.equal(await languageOptions.count(), 2, 'both supported languages are available');
  await languageOptions.nth(0).click();
  assert.equal(await languageButton.getAttribute('aria-expanded'), 'false');
  await languageButton.click();
  await languageOptions.nth(1).click();
  assert.equal(await languageButton.getAttribute('aria-expanded'), 'false');

  const platformImageDimensions = await page.evaluate(async () => {
    const dimensions = async (path) => {
      const image = new Image();
      image.src = new URL(path, document.baseURI).href;
      await image.decode();
      return { width: image.naturalWidth, height: image.naturalHeight };
    };
    return {
      appleTouchIcon: await dimensions('icons/apple-touch-icon.png'),
      socialPreview: await dimensions('og-image.png'),
    };
  });
  assert.deepEqual(platformImageDimensions.appleTouchIcon, { width: 180, height: 180 });
  assert.deepEqual(platformImageDimensions.socialPreview, { width: 1200, height: 630 });
  assert.equal(await desktopLogo.isVisible(), true, 'horizontal logo is visible on desktop');
  assert.equal(await compactLogo.isVisible(), false, 'compact logo is hidden on desktop');
  await page.setViewportSize({ width: 390, height: 844 });
  assert.equal(await desktopLogo.isVisible(), false, 'horizontal logo is hidden on mobile');
  assert.equal(await compactLogo.isVisible(), true, 'compact logo is visible on mobile');

  // Active navigation must keep the same Amber hierarchy in both themes.
  await page.setViewportSize({ width: 1280, height: 800 });
  const activeNavigation = page.locator('header nav a[aria-current="page"]').first();
  await activeNavigation.waitFor({ state: 'visible' });
  const lightNavigationColors = await page.evaluate(() => {
    const active = document.querySelector('header nav a[aria-current="page"]');
    if (!active) throw new Error('The active desktop navigation item is missing.');

    // Test the explicit light-theme contract independently of the user's
    // persisted preference and leave the page in the same known state.
    document.documentElement.dataset.theme = 'light';
    return {
      color: getComputedStyle(active).color,
      background: getComputedStyle(active).backgroundColor,
    };
  });
  assert.equal(lightNavigationColors.color, 'rgb(138, 76, 15)');
  assert.equal(lightNavigationColors.background, 'rgba(154, 90, 19, 0.12)');

  // On a touch phone, the compact brand mark and mobile menu must remain usable
  // in portrait and landscape, including landscape widths above Tailwind's md breakpoint.
  const mobilePage = await browser.newPage({
    viewport: { width: 390, height: 844 },
    deviceScaleFactor: 1,
    isMobile: true,
    hasTouch: true,
  });
  await mobilePage.goto(origin, { waitUntil: 'networkidle' });
  const mobileMenuButton = mobilePage.locator('header button[aria-controls="mobile-navigation"]');
  assert.equal(await mobileMenuButton.isVisible(), true);
  await mobileMenuButton.click();
  const mobileNavigation = mobilePage.locator('#mobile-navigation');
  await mobileNavigation.waitFor({ state: 'visible' });
  const mobileThemeToggle = mobileNavigation.locator('#mobile-theme-toggle');
  assert.equal(await mobileThemeToggle.isVisible(), true);
  const mobileLanguage = mobilePage.locator('header #mobile-language-preference');
  assert.equal(await mobileLanguage.isVisible(), true);
  await mobileLanguage.click();
  const mobileLanguageMenu = mobilePage.locator('#mobile-language-preference-menu');
  await mobileLanguageMenu.waitFor({ state: 'visible' });
  assert.equal(await mobileLanguageMenu.locator('button').count(), 2);
  await mobileLanguage.click();
  const mobileInitialTheme = await mobilePage.locator('html').getAttribute('data-theme');
  assert.equal(
    await mobileThemeToggle
      .locator('svg')
      .getAttribute('class')
      .then((value) =>
        value?.includes(mobileInitialTheme === 'dark' ? 'lucide-moon' : 'lucide-sun'),
      ),
    true,
    'mobile theme icon should represent the active appearance',
  );
  await mobileThemeToggle.click();
  const mobileToggledTheme = mobileInitialTheme === 'dark' ? 'light' : 'dark';
  assert.equal(await mobilePage.locator('html').getAttribute('data-theme'), mobileToggledTheme);
  assert.equal(
    await mobileThemeToggle
      .locator('svg')
      .getAttribute('class')
      .then((value) =>
        value?.includes(mobileToggledTheme === 'dark' ? 'lucide-moon' : 'lucide-sun'),
      ),
    true,
    'mobile theme icon should update with the active appearance',
  );
  await mobilePage.setViewportSize({ width: 844, height: 390 });
  assert.equal(
    await mobileMenuButton.isVisible(),
    true,
    'landscape touch phone keeps compact navigation',
  );
  await mobilePage.close();

  assert.deepEqual(pageErrors, [], 'application should not throw uncaught browser errors');

  // Render every expression at the smallest intended icon size and verify
  // that the production SVG assets load without clipping or broken requests.
  const mascotPage = await browser.newPage({ viewport: { width: 390, height: 844 } });
  const mascotErrors = [];
  mascotPage.on('pageerror', (error) => mascotErrors.push(error.message));
  const stylesheets = await page
    .locator('link[rel="stylesheet"]')
    .evaluateAll((links) => links.map((link) => link.href));
  const expressionFiles = [
    ['happy', 'mascot-master.svg'],
    ['curious', 'expressions/mascot-curious.svg'],
    ['mischievous', 'expressions/mascot-mischievous.svg'],
    ['sad', 'expressions/mascot-sad.svg'],
    ['sleepy', 'expressions/mascot-sleepy.svg'],
    ['focused', 'expressions/mascot-focused.svg'],
  ];
  const expressionMarkup = expressionFiles
    .map(
      ([name, file]) => `
        <figure data-expression="${name}">
          <div class="arcade-mascot arcade-mascot--companion arcade-mascot--static"
               style="width:32px;height:32px;min-height:32px;flex:0 0 32px">
            <div class="arcade-mascot-stage" style="width:100%">
              <img class="arcade-mascot-art" src="brand/mascot/${file}" alt="" />
            </div>
          </div>
        </figure>`,
    )
    .join('');
  const poseMarkup = ['neutral', 'exploring', 'celebrating', 'resting']
    .map(
      (pose) => `
        <div data-pose="${pose}"
             class="arcade-mascot arcade-mascot--companion arcade-mascot--static arcade-mascot--pose-${pose}"
             style="width:64px;height:64px;min-height:64px;flex:0 0 64px">
          <div class="arcade-mascot-stage" style="width:100%">
            <img class="arcade-mascot-art" src="brand/mascot/mascot-master.svg" alt="" />
          </div>
        </div>`,
    )
    .join('');
  await mascotPage.setContent(`
    <!doctype html>
    <html><head><base href="${origin}/">
      ${stylesheets.map((href) => `<link rel="stylesheet" href="${href}">`).join('')}
    </head><body>
      <main>
        <section aria-label="Mascot expressions at 32 pixels">${expressionMarkup}</section>
        <section aria-label="Mascot pose variants">${poseMarkup}</section>
      </main>
    </body></html>
  `);
  const expressionImages = mascotPage.locator('[data-expression] img');
  await expressionImages.evaluateAll((images) =>
    Promise.all(images.map((image) => image.decode())),
  );
  assert.equal(await expressionImages.count(), 6, 'all six expression assets are rendered');
  const expressionSizes = await expressionImages.evaluateAll((images) =>
    images.map((image) => ({
      loaded: image.complete && image.naturalWidth === 256 && image.naturalHeight === 256,
      width: image.getBoundingClientRect().width,
      height: image.getBoundingClientRect().height,
    })),
  );
  for (const [index, size] of expressionSizes.entries()) {
    assert.ok(
      size.loaded,
      `${expressionFiles[index][0]} SVG should load at its native 256px canvas`,
    );
    assert.equal(size.width, 32, 'expression should render at 32 CSS pixels wide');
    assert.equal(size.height, 32, 'expression should render at 32 CSS pixels high');
  }
  const poseTransforms = await mascotPage
    .locator('[data-pose] img')
    .evaluateAll((images) => images.map((image) => getComputedStyle(image).transform));
  assert.equal(poseTransforms.length, 4, 'all four pose variants are rendered');
  assert.equal(poseTransforms[0], 'none', 'neutral pose keeps the master artwork unchanged');
  for (const transform of poseTransforms.slice(1)) {
    assert.notEqual(transform, 'none', 'non-neutral poses apply their artwork treatment');
  }
  assert.deepEqual(mascotErrors, [], 'mascot preview should not throw browser errors');
  await mascotPage.close();
} finally {
  await browser?.close();
  server.kill('SIGTERM');
}
