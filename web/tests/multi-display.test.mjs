import assert from 'node:assert/strict';
import test from 'node:test';
import { copyRgbaFramebuffer, mapPointerCoordinates } from '../src/emulator/display.ts';

test('pointer coordinates map CSS pixels to native display pixels', () => {
  const rect = { left: 100, top: 50, width: 512, height: 384 };
  assert.deepEqual(mapPointerCoordinates(356, 242, rect, { width: 256, height: 192 }), {
    x: 128,
    y: 96,
  });
});

test('pointer coordinates clamp outside positions to display edges', () => {
  const rect = { left: 10, top: 20, width: 100, height: 100 };
  const display = { width: 256, height: 192 };
  assert.deepEqual(mapPointerCoordinates(-20, -10, rect, display), { x: 0, y: 0 });
  assert.deepEqual(mapPointerCoordinates(500, 500, rect, display), { x: 255, y: 191 });
});

test('zero-sized canvas or display cannot produce pointer coordinates', () => {
  assert.equal(
    mapPointerCoordinates(
      1,
      1,
      { left: 0, top: 0, width: 0, height: 10 },
      { width: 256, height: 192 },
    ),
    null,
  );
  assert.equal(
    mapPointerCoordinates(
      1,
      1,
      { left: 0, top: 0, width: 10, height: 10 },
      { width: 0, height: 192 },
    ),
    null,
  );
});

test('framebuffer copy removes row padding without mixing display rows', () => {
  // Two 1-pixel RGBA rows, with two padding bytes after each row.
  const source = new Uint8Array([1, 2, 3, 4, 90, 91, 5, 6, 7, 8, 92, 93]);
  const destination = new Uint8ClampedArray(8);
  assert.equal(
    copyRgbaFramebuffer(source, destination, { width: 1, height: 2, strideBytes: 6 }),
    true,
  );
  assert.deepEqual([...destination], [1, 2, 3, 4, 5, 6, 7, 8]);
});

test('framebuffer copy supports tightly packed rows and rejects invalid layouts', () => {
  const source = new Uint8Array([10, 11, 12, 13, 20, 21, 22, 23]);
  const destination = new Uint8ClampedArray(8);
  assert.equal(
    copyRgbaFramebuffer(source, destination, { width: 1, height: 2, strideBytes: 0 }),
    true,
  );
  assert.deepEqual([...destination], [...source]);
  assert.equal(
    copyRgbaFramebuffer(source, destination, { width: 1, height: 2, strideBytes: 3 }),
    false,
  );
  assert.equal(
    copyRgbaFramebuffer(source.subarray(0, 4), destination, {
      width: 1,
      height: 2,
      strideBytes: 4,
    }),
    false,
  );
});
