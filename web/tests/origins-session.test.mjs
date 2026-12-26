import assert from 'node:assert/strict';
import { existsSync, readFileSync } from 'node:fs';
import { test } from 'node:test';
import { createInput, readGamepad } from '../src/games/origins/input.ts';
import { createOriginsEngine } from '../src/games/origins/originsEngine.ts';

const wasm = new URL('../src/wasm/origins.js', import.meta.url);

function key(type, code) {
  return Object.assign(new Event(type, { cancelable: true }), { code, repeat: false });
}

test('a key tapped between two ticks is read once', () => {
  const target = new EventTarget();
  const input = createInput(target);
  target.dispatchEvent(key('keydown', 'Space'));
  target.dispatchEvent(key('keyup', 'Space'));
  assert.equal(input.read().jump, true);
  assert.equal(input.read().jump, false);
});

test('the left stick has a dead zone', () => {
  const pad = (x) => readGamepad({ buttons: [], axes: [x] });
  assert.equal(pad(0.2).right, false);
  assert.equal(pad(0.8).right, true);
  assert.equal(pad(-0.8).left, true);
});

// Needs origins.js and origins.wasm from the Emscripten build in src/wasm.
test('the test level can be completed', { skip: !existsSync(wasm) }, async () => {
  const { default: factory } = await import(wasm.href);
  const signal = new AbortController().signal;
  const engine = await createOriginsEngine(factory, signal);
  const level = readFileSync(
    new URL('../src/games/origins/levels/test-level.json', import.meta.url),
    'utf8',
  );
  await engine.initialize(level, signal);

  // Where the scripted player jumps (on the ground) and switches world.
  const jumps = [184, 544, 612, 722];
  const switches = [380, 560];
  const events = [];
  let jumping = false;
  for (let tick = 0; tick < 1200; tick++) {
    const { player } = engine.getSnapshot();
    const { x } = player.current;
    const grounded = !['jump', 'fall'].includes(player.animation);
    if (grounded) jumping = x >= jumps[0];
    if (jumping && grounded) jumps.shift();
    const switchWorld = x >= switches[0];
    if (switchWorld) switches.shift();
    engine.update({ left: false, right: true, jump: jumping, switchWorld, restart: false });
    events.push(...engine.drainEvents().map((event) => event.type));
  }
  assert.ok(!events.includes('player-died'));
  assert.ok(events.includes('level-completed'));
  engine.destroy();
});
