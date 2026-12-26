import assert from 'node:assert/strict';
import { test } from 'node:test';
import { createGameRegistry } from '../src/games/runtime/gameRegistry.ts';
import { FIXED_STEP_MS, createGameRuntime } from '../src/games/runtime/gameRuntime.ts';

function fakeSession(log, name, overrides = {}) {
  return {
    initialize: async () => {},
    update: () => log.push(`${name}:update`),
    render: () => log.push(`${name}:render`),
    pause: () => log.push(`${name}:pause`),
    resume: () => log.push(`${name}:resume`),
    save: async () => log.push(`${name}:save`),
    destroy: async () => log.push(`${name}:destroy`),
    ...overrides,
  };
}

function setup(sessions) {
  const frames = new Map();
  const errors = [];
  let handle = 0;
  const runtime = createGameRuntime({
    createSession: async (gameId) => sessions[gameId],
    requestFrame: (callback) => {
      frames.set(++handle, callback);
      return handle;
    },
    cancelFrame: (id) => frames.delete(id),
    onError: (error) => errors.push(error),
  });
  const step = (timeMs) => {
    const pending = [...frames.values()];
    frames.clear();
    pending.forEach((callback) => callback(timeMs));
  };
  return { runtime, step, frames, errors };
}

test('runs one update per elapsed fixed step, then renders once', async () => {
  const log = [];
  const { runtime, step } = setup({ a: fakeSession(log, 'a') });
  await runtime.launch('a', { saveSlot: 0 });
  step(0);
  log.length = 0;
  step(FIXED_STEP_MS * 2.5);
  assert.deepEqual(log, ['a:update', 'a:update', 'a:render']);
});

test('caps the simulated time after a long stall', async () => {
  const log = [];
  const { runtime, step } = setup({ a: fakeSession(log, 'a') });
  await runtime.launch('a', { saveSlot: 0 });
  step(0);
  log.length = 0;
  step(60_000);
  const updates = log.filter((entry) => entry === 'a:update').length;
  assert.ok(updates >= 14 && updates <= 15);
});

test('does not catch up on the paused time', async () => {
  const log = [];
  const { runtime, step, frames } = setup({ a: fakeSession(log, 'a') });
  await runtime.launch('a', { saveSlot: 0 });
  step(0);
  runtime.pause();
  assert.equal(frames.size, 0);
  runtime.resume();
  log.length = 0;
  step(10_000);
  assert.deepEqual(log, ['a:render']);
});

test('a superseded launch destroys its session and never runs', async () => {
  const log = [];
  let finish;
  const slow = fakeSession(log, 'slow', {
    initialize: () => new Promise((resolve) => (finish = resolve)),
  });
  const { runtime, frames } = setup({ slow, fast: fakeSession(log, 'fast') });
  const first = runtime.launch('slow', { saveSlot: 0 });
  await new Promise((resolve) => setImmediate(resolve));
  await runtime.launch('fast', { saveSlot: 0 });
  finish();
  await assert.rejects(first, { code: 'launch-aborted' });
  assert.deepEqual(log, ['slow:destroy']);
  assert.equal(runtime.getStatus(), 'running');
  assert.equal(frames.size, 1);
});

test('stop saves before destroying and returns to idle', async () => {
  const log = [];
  const { runtime, frames } = setup({ a: fakeSession(log, 'a') });
  await runtime.launch('a', { saveSlot: 0 });
  await runtime.stop();
  assert.deepEqual(log, ['a:save', 'a:destroy']);
  assert.equal(runtime.getStatus(), 'idle');
  assert.equal(frames.size, 0);
});

test('a crashing session is destroyed without being saved', async () => {
  const log = [];
  const broken = fakeSession(log, 'a', {
    update: () => {
      throw new Error('boom');
    },
  });
  const { runtime, step, errors } = setup({ a: broken });
  await runtime.launch('a', { saveSlot: 0 });
  step(0);
  step(FIXED_STEP_MS * 2);
  await runtime.stop();
  assert.deepEqual(log, ['a:render', 'a:destroy']);
  assert.equal(errors[0].code, 'session-failed');
});

test('a pause requested while loading is honoured', async () => {
  const { runtime, frames } = setup({ a: fakeSession([], 'a') });
  const launch = runtime.launch('a', { saveSlot: 0 });
  runtime.pause();
  await launch;
  assert.equal(runtime.getStatus(), 'paused');
  assert.equal(frames.size, 0);
});

test('the registry loads factories on demand and rejects duplicates', async () => {
  const registry = createGameRegistry();
  let loads = 0;
  registry.register('origins', async () => ++loads);
  assert.equal(loads, 0);
  assert.equal(await registry.get('origins'), 1);
  assert.equal(await registry.get('missing'), undefined);
  assert.throws(() => registry.register('origins', async () => 0));
});
