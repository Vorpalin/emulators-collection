import test from 'node:test';
import assert from 'node:assert/strict';
import { keyLabelFor } from '../src/emulator/keyboardLabels.ts';

test('keyboard modifier labels follow the selected language', () => {
  assert.equal(keyLabelFor('ShiftRight', null, 'en'), 'Shift right');
  assert.equal(keyLabelFor('ShiftRight', null, 'fr'), 'Maj droite');
  assert.equal(keyLabelFor('ShiftLeft', null, 'fr'), 'Maj gauche');
  assert.equal(keyLabelFor('ControlRight', null, 'fr'), 'Ctrl droite');
  assert.equal(keyLabelFor('AltLeft', null, 'fr'), 'Alt gauche');
});

test('common special keys are translated into French', () => {
  assert.equal(keyLabelFor('Space', null, 'fr'), 'Espace');
  assert.equal(keyLabelFor('Enter', null, 'fr'), 'Entrée');
  assert.equal(keyLabelFor('Backspace', null, 'fr'), 'Retour arrière');
  assert.equal(keyLabelFor('Tab', null, 'fr'), 'Tabulation');
});

test('physical keyboard layout labels remain unchanged', () => {
  const layout = new Map([['KeyQ', 'a']]);
  assert.equal(keyLabelFor('KeyQ', layout, 'fr'), 'A');
  assert.equal(keyLabelFor('ArrowRight', null, 'fr'), '→');
});
