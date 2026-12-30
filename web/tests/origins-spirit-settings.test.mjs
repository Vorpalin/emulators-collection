import assert from 'node:assert/strict';
import { test } from 'node:test';
import {
  isSpiritIntensity,
  resolveSpiritIntensity,
  SPIRIT_INTENSITIES,
} from '../src/games/origins/spiritSettings.ts';

test('only the three documented intensity values are accepted', () => {
  assert.deepEqual(SPIRIT_INTENSITIES, ['discreet', 'normal', 'expressive']);
  for (const value of SPIRIT_INTENSITIES) assert.equal(isSpiritIntensity(value), true);
  assert.equal(isSpiritIntensity('maximum'), false);
  assert.equal(isSpiritIntensity(null), false);
});

test('a per-save value overrides the global value while null inherits it', () => {
  assert.equal(resolveSpiritIntensity('expressive', null), 'expressive');
  assert.equal(resolveSpiritIntensity('expressive', 'discreet'), 'discreet');
  assert.equal(resolveSpiritIntensity('discreet', 'normal'), 'normal');
});
