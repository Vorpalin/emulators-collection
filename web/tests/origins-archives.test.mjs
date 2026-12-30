import assert from 'node:assert/strict';
import test from 'node:test';
import { archiveEntries } from '../src/games/origins/archives.ts';

test('archives only expose discoveries present in the save', () => {
  const entries = archiveEntries(['fragment-1', 'unknown', 'anomaly-2'], 'en');

  assert.deepEqual(
    entries.map((entry) => entry.id),
    ['fragment-1', 'anomaly-2'],
  );
});

test('archive entries have localized French titles and text', () => {
  const [entry] = archiveEntries(['fragment-1'], 'fr');

  assert.equal(entry.title, 'Un signal dans la poussière');
  assert.match(entry.body, /journal de démarrage/);
});

test('unknown language falls back to English', () => {
  const [entry] = archiveEntries(['fragment-5'], 'de');

  assert.equal(entry.title, 'A path forward');
});
