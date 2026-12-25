import assert from 'node:assert/strict';
import { existsSync } from 'node:fs';
import { test } from 'node:test';
import { createOriginsEngine } from '../src/games/origins/originsEngine.ts';

const idle = { left: false, right: false, jump: false, switchWorld: false, restart: false };
const signal = new AbortController().signal;
const wasm = new URL('../src/wasm/origins.js', import.meta.url);

function box(id, x, y, width, height) {
  return { id, x, y, width, height };
}

const level = JSON.stringify({
  schemaVersion: 1,
  id: 'test',
  size: { width: 640, height: 384 },
  gameplay: {
    spawn: { x: 32, y: 306, worldState: 'dormant' },
    colliders: [{ ...box('floor', 0, 320, 640, 64), type: 'solid', activeIn: 'both' }],
    checkpoints: [],
    discoveries: [],
    exit: box('exit', 600, 288, 24, 32),
  },
});

test('the adapter parses the module output and releases it once', async () => {
  let deleted = 0;
  class Fake {
    initialize = () => false;
    update = (...actions) => (this.actions = actions);
    getSnapshot = () => JSON.stringify({ actions: this.actions });
    delete = () => deleted++;
  }
  const engine = await createOriginsEngine(async () => ({ OriginsEngine: Fake }), signal);
  engine.update({ ...idle, right: true });
  assert.deepEqual(engine.getSnapshot().actions, [false, true, false, false, false]);
  await assert.rejects(engine.initialize('{}', signal), { code: 'initialization-failed' });
  engine.destroy();
  engine.destroy();
  assert.equal(deleted, 1);
  assert.throws(() => engine.update(idle), { code: 'session-failed' });
});

test('a cancelled creation does not load the module', async () => {
  const load = () => assert.fail('loaded');
  await assert.rejects(createOriginsEngine(load, AbortSignal.abort()), { name: 'AbortError' });
});

// Needs origins.js and origins.wasm from the Emscripten build in src/wasm.
test(
  'the WASM module plays, saves and rejects invalid data',
  { skip: !existsSync(wasm) },
  async () => {
    const { default: factory } = await import(wasm.href);
    const engine = await createOriginsEngine(factory, signal);
    await assert.rejects(engine.initialize('nonsense', signal), { code: 'initialization-failed' });
    await assert.rejects(engine.initialize('{"id":"x"}', signal), {
      code: 'initialization-failed',
    });
    await engine.initialize(level, signal);
    engine.update({ ...idle, jump: true });
    assert.equal(engine.getSnapshot().player.animation, 'jump');
    assert.deepEqual(engine.drainEvents(), [{ seq: 1, type: 'player-jumped' }]);
    assert.equal(engine.loadState('{}'), false);
    assert.equal(engine.loadState(engine.saveState()), true);
    engine.destroy();
  },
);
