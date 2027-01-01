import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { fileURLToPath } from 'node:url';
import { dirname, resolve } from 'node:path';
import test from 'node:test';

const root = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const mascotDir = resolve(root, 'public/brand/mascot');
const expressions = ['happy', 'curious', 'mischievous', 'sad', 'sleepy', 'focused'];

async function readExpression(expression) {
  const filename =
    expression === 'happy' ? 'mascot-master.svg' : `expressions/mascot-${expression}.svg`;
  return readFile(resolve(mascotDir, filename), 'utf8');
}

test('all six mascot expressions provide a valid, consistent SVG canvas', async () => {
  for (const expression of expressions) {
    const svg = await readExpression(expression);
    assert.match(svg, /<svg\b[^>]*viewBox="0 0 256 256"/, `${expression} has the shared canvas`);
    assert.match(
      svg,
      /<title[^>]*>PortalByte digital spirit mascot<\/title>/,
      `${expression} is branded PortalByte and has an accessible title`,
    );
    assert.doesNotMatch(
      svg,
      /Emulators Collection/,
      `${expression} does not expose the legacy brand`,
    );
    assert.match(svg, /<desc[\s\S]*?<\/desc>/, `${expression} has an accessible description`);
    assert.match(svg, /class="mascot-face"/, `${expression} defines facial artwork`);
  }
});

test('expression variants preserve the master silhouette and each has distinct facial artwork', async () => {
  const assets = await Promise.all(expressions.map(readExpression));
  const silhouette = (svg) => svg.match(/d="(M128 28[^"]+)"/)?.[1];
  const face = (svg) => svg.slice(svg.indexOf('class="mascot-face"'));

  assert.ok(silhouette(assets[0]), 'the master silhouette is present');
  for (const svg of assets.slice(1)) {
    assert.equal(silhouette(svg), silhouette(assets[0]), 'the body silhouette matches the master');
  }
  assert.equal(
    new Set(assets.map(face)).size,
    expressions.length,
    'all facial designs are distinct',
  );
});

test('mascot reduced-motion styles explicitly disable every animated reaction', async () => {
  const css = await readFile(resolve(root, 'src/components/RetroGhostMascot.css'), 'utf8');
  const reducedMotion = css.match(
    /@media \(prefers-reduced-motion: reduce\)\s*\{([\s\S]*?)\n\}/,
  )?.[1];

  assert.ok(reducedMotion, 'reduced-motion media query exists');
  assert.match(reducedMotion, /animation:\s*none\s*!important/);
  assert.match(reducedMotion, /arcade-mascot--happy/);
  assert.match(reducedMotion, /arcade-mascot--teleport/);
});

test('all four mascot poses are exposed and have dedicated artwork treatments', async () => {
  const component = await readFile(resolve(root, 'src/components/RetroGhostMascot.tsx'), 'utf8');
  const css = await readFile(resolve(root, 'src/components/RetroGhostMascot.css'), 'utf8');
  for (const pose of ['neutral', 'exploring', 'celebrating', 'resting']) {
    assert.match(component, new RegExp(`'${pose}'`), `${pose} pose is part of the component API`);
    assert.ok(
      css.includes(`.arcade-mascot--pose-${pose} .arcade-mascot-art`),
      `${pose} has a visual treatment`,
    );
  }
  assert.match(component, /pose = 'neutral'/, 'neutral is the default pose');
});

test('Digital Spirit keeps its approved artwork and uses restrained decorative motion', async () => {
  const css = await readFile(resolve(root, 'src/components/RetroGhostMascot.css'), 'utf8');
  assert.match(css, /\.arcade-mascot-aura/);
  assert.match(css, /\.arcade-mascot-stage::before/);
  assert.match(css, /\.arcade-mascot-stage::after/);
  assert.match(css, /arcade-spirit-aura/);
  assert.match(css, /arcade-spirit-pixel-left/);
  assert.match(css, /arcade-spirit-pixel-right/);
  assert.match(css, /\.arcade-mascot--logo \.arcade-mascot-stage::before/);
  assert.match(css, /@media \(prefers-reduced-motion: reduce\)/);
});
