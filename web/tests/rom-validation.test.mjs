import assert from 'node:assert/strict';
import test from 'node:test';
import { validateRomFile } from '../src/lib/romValidation.ts';

test('empty ROM files are rejected', () => {
  assert.match(validateRomFile({ name: 'game.gb', size: 0 }, 'gameboy') ?? '', /empty/i);
});

test('supported extensions are accepted case-insensitively', () => {
  assert.equal(validateRomFile({ name: 'GAME.GBC', size: 1024 }, 'gameboy'), null);
  assert.equal(validateRomFile({ name: 'game.SMD', size: 1024 }, 'megadrive'), null);
});

test('a ROM extension that belongs to another system is rejected', () => {
  assert.match(validateRomFile({ name: 'game.gb', size: 1024 }, 'nes') ?? '', /extension/i);
  assert.match(validateRomFile({ name: 'game.zip', size: 1024 }, 'megadrive') ?? '', /extension/i);
});

test('the system check can be omitted for generic validation', () => {
  assert.equal(validateRomFile({ name: 'archive.rom', size: 1024 }), null);
});
