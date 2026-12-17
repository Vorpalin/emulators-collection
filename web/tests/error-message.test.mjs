import assert from 'node:assert/strict';
import test from 'node:test';
import { toErrorMessage } from '../src/lib/errorMessage.ts';

test('returns Error and string messages', () => {
  assert.equal(toErrorMessage(new Error('Storage unavailable')), 'Storage unavailable');
  assert.equal(toErrorMessage('ROM is invalid'), 'ROM is invalid');
});

test('uses a stable fallback for empty and non-message values', () => {
  assert.equal(toErrorMessage(null), 'Something went wrong. Please try again.');
  assert.equal(toErrorMessage({ code: 500 }), 'Something went wrong. Please try again.');
  assert.equal(toErrorMessage(new Error('  '), 'Import failed.'), 'Import failed.');
});
