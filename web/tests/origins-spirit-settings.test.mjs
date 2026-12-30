import assert from 'node:assert/strict';
import { test } from 'node:test';
import {
  isSpiritIntensity,
  readGlobalSpiritIntensity,
  resolveSpiritIntensity,
  writeGlobalSpiritIntensity,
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

test('the global intensity defaults to normal and persists valid choices', () => {
  const values = new Map();
  Object.defineProperty(globalThis, 'localStorage', {
    configurable: true,
    value: {
      getItem: (key) => values.get(key) ?? null,
      setItem: (key, value) => values.set(key, value),
    },
  });

  assert.equal(readGlobalSpiritIntensity(), 'normal');
  writeGlobalSpiritIntensity('expressive');
  assert.equal(readGlobalSpiritIntensity(), 'expressive');
  values.set('portalbyte-origins-spirit-intensity', '"invalid"');
  assert.equal(readGlobalSpiritIntensity(), 'normal');

  delete globalThis.localStorage;
});
