import assert from 'node:assert/strict';
import test from 'node:test';
import { sampledGlowColor } from '../src/lib/screenGlow.ts';

test('ignores fully transparent pixels', () => {
  assert.equal(sampledGlowColor(new Uint8ClampedArray([255, 0, 0, 0])), null);
});

test('averages only visible pixels and rounds channels', () => {
  assert.equal(
    sampledGlowColor(new Uint8ClampedArray([10, 20, 30, 255, 30, 40, 50, 255, 255, 0, 0, 0])),
    'rgba(20, 30, 40, .38)',
  );
});
