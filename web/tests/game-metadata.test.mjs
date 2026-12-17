import assert from 'node:assert/strict';
import test from 'node:test';
import { normalizeGameTitle } from '../src/lib/gameMetadata.ts';

test('trims surrounding whitespace and removes control characters', () => {
  assert.equal(normalizeGameTitle('  Zelda\u0000: Link  '), 'Zelda: Link');
});

test('rejects empty titles after normalization', () => {
  assert.throws(() => normalizeGameTitle(' \u0000 '), /cannot be empty/i);
});

test('rejects titles longer than the library limit', () => {
  assert.throws(() => normalizeGameTitle('x'.repeat(81)), /80 characters/i);
});
