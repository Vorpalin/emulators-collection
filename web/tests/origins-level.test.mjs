import assert from 'node:assert/strict';
import { existsSync, readFileSync } from 'node:fs';
import { test } from 'node:test';
import { createOriginsEngine } from '../src/games/origins/originsEngine.ts';

const wasm = new URL('../src/wasm/origins.js', import.meta.url);
const level = new URL('../src/games/origins/levels/boot-sector.json', import.meta.url);

// A full run going right: jump (j) or switch world (s) once the player reaches x.
const RUN = `j150 j402 j535 j702 j918 s1240 s1490 j1650 j1820 j2482 s2500 j2550 j2882 s2900
  j2950 s3170 j3410 j3485 j3882 s3900 j3950 s3970 j4030 s4045 j4294 j4455 j4525 j4774`;

// Needs origins.js and origins.wasm from the Emscripten build in src/wasm.
test('Boot Sector can be completed with every discovery', { skip: !existsSync(wasm) }, async () => {
  const { default: factory } = await import(wasm.href);
  const signal = new AbortController().signal;
  const engine = await createOriginsEngine(factory, signal);
  await engine.initialize(readFileSync(level, 'utf8'), signal);

  const steps = RUN.split(/\s+/).map((step) => ({ action: step[0], x: Number(step.slice(1)) }));
  const events = [];
  let jump = false;
  let airborne = false;
  for (let tick = 0; tick < 5000 && !events.includes('level-completed'); tick++) {
    const { player } = engine.getSnapshot();
    const grounded = !['jump', 'fall'].includes(player.animation);
    // The button is held until the player lands again.
    if (jump && !grounded) airborne = true;
    else if (jump && airborne) jump = false;
    let switchWorld = false;
    const next = steps[0];
    if (next && player.current.x >= next.x) {
      if (next.action === 's') {
        switchWorld = true;
        steps.shift();
      } else if (!jump && grounded) {
        jump = true;
        airborne = false;
        steps.shift();
      }
    }
    engine.update({ left: false, right: true, jump, switchWorld, restart: false });
    events.push(...engine.drainEvents().map((event) => event.type));
  }
  assert.ok(!events.includes('player-died'));
  assert.ok(events.includes('level-completed'));
  assert.equal(events.filter((type) => type === 'discovery-found').length, 8);
  assert.equal(events.filter((type) => type === 'checkpoint-reached').length, 6);
  engine.destroy();
});
