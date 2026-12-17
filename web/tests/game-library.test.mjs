import assert from 'node:assert/strict';
import test from 'node:test';
import { filterAndSortGames } from '../src/lib/gameLibrary.ts';

const games = [
  { id: '1', title: 'Zelda', system: 'gameboy', created_at: '2026-01-01T00:00:00Z' },
  { id: '2', title: 'Sonic', system: 'megadrive', created_at: '2026-03-01T00:00:00Z' },
  { id: '3', title: 'Metroid', system: 'nes', created_at: '2026-02-01T00:00:00Z' },
];

test('filters by system and case-insensitive title query', () => {
  assert.deepEqual(filterAndSortGames(games, 'gameboy', ' zEL ', 'recent').map((g) => g.id), ['1']);
  assert.deepEqual(filterAndSortGames(games, 'all', 'son', 'recent').map((g) => g.id), ['2']);
});

test('sorts alphabetically in both directions', () => {
  assert.deepEqual(filterAndSortGames(games, 'all', '', 'az').map((g) => g.title), ['Metroid', 'Sonic', 'Zelda']);
  assert.deepEqual(filterAndSortGames(games, 'all', '', 'za').map((g) => g.title), ['Zelda', 'Sonic', 'Metroid']);
});

test('sorts by creation date without mutating the original array', () => {
  assert.deepEqual(filterAndSortGames(games, 'all', '', 'oldest').map((g) => g.id), ['1', '3', '2']);
  assert.deepEqual(games.map((g) => g.id), ['1', '2', '3']);
});
