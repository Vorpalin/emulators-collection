import assert from 'node:assert/strict';
import test from 'node:test';
import { keyLabelFor } from '../src/emulator/keyboardLabels.ts';

test('special keys use stable readable labels', () => {
  assert.equal(keyLabelFor('ArrowUp', null), '↑');
  assert.equal(keyLabelFor('ArrowLeft', null), '←');
  assert.equal(keyLabelFor('Space', null), 'Space');
  assert.equal(keyLabelFor('ShiftRight', null), 'Shift right');
});

test('letter and digit codes have readable fallback labels', () => {
  assert.equal(keyLabelFor('KeyK', null), 'K');
  assert.equal(keyLabelFor('Digit2', null), '2');
  assert.equal(keyLabelFor('Numpad7', null), 'Num 7');
});

test('browser layout map takes precedence for printed characters', () => {
  const azerty = new Map([
    ['KeyQ', 'a'],
    ['KeyA', 'q'],
    ['Digit1', '&'],
  ]);
  assert.equal(keyLabelFor('KeyQ', azerty), 'A');
  assert.equal(keyLabelFor('KeyA', azerty), 'Q');
  assert.equal(keyLabelFor('Digit1', azerty), '&');
});

test('unknown codes are preserved as a fallback', () => {
  assert.equal(keyLabelFor('IntlBackslash', null), 'IntlBackslash');
});
