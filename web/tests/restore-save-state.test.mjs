import assert from 'node:assert/strict';
import test from 'node:test';
import { restoreSaveState } from '../src/lib/restoreSaveState.ts';

function createSession({ paused = false, result = true, throws = false } = {}) {
  const calls = [];
  const session = {
    isPaused: paused,
    pause() {
      calls.push('pause');
      this.isPaused = true;
    },
    resume() {
      calls.push('resume');
      this.isPaused = false;
    },
    loadState(data) {
      calls.push(['loadState', data]);
      if (throws) throw new Error('invalid state');
      return result;
    },
  };
  return { session, calls };
}

test('restoring a state pauses and resumes a running session', () => {
  const { session, calls } = createSession();
  assert.equal(restoreSaveState(session, 'state'), true);
  assert.deepEqual(calls, ['pause', ['loadState', 'state'], 'resume']);
  assert.equal(session.isPaused, false);
});

test('restoring a state preserves an already paused session', () => {
  const { session, calls } = createSession({ paused: true });
  assert.equal(restoreSaveState(session, 'state'), true);
  assert.deepEqual(calls, [['loadState', 'state']]);
  assert.equal(session.isPaused, true);
});

test('a rejected state restores the original running state', () => {
  const { session, calls } = createSession({ result: false });
  assert.equal(restoreSaveState(session, 'bad-state'), false);
  assert.deepEqual(calls, ['pause', ['loadState', 'bad-state'], 'resume']);
  assert.equal(session.isPaused, false);
});

test('a thrown load error still resumes a session that was running', () => {
  const { session, calls } = createSession({ throws: true });
  assert.throws(() => restoreSaveState(session, 'bad-state'), /invalid state/);
  assert.deepEqual(calls, ['pause', ['loadState', 'bad-state'], 'resume']);
  assert.equal(session.isPaused, false);
});
