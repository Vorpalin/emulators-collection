import assert from 'node:assert/strict';
import test from 'node:test';
import { integerScaleSize } from '../src/lib/integerScale.ts';

test('integer scaling chooses the largest whole pixel scale that fits', () => {
  assert.deepEqual(integerScaleSize(800, 600, 160, 144), {
    width: '640px',
    height: '576px',
  });
});

test('integer scaling uses the limiting container dimension', () => {
  assert.deepEqual(integerScaleSize(500, 700, 256, 240), {
    width: '256px',
    height: '240px',
  });
});

test('integer scaling falls back when the native image does not fit', () => {
  assert.equal(integerScaleSize(120, 100, 160, 144), null);
});

test('integer scaling rejects empty and non-finite dimensions', () => {
  assert.equal(integerScaleSize(0, 100, 160, 144), null);
  assert.equal(integerScaleSize(Number.NaN, 100, 160, 144), null);
  assert.equal(integerScaleSize(100, 100, 0, 144), null);
});
