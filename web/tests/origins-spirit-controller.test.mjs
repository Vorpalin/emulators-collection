import assert from 'node:assert/strict';
import { test } from 'node:test';
import { createSpiritController } from '../src/games/origins/spiritController.ts';

const snapshot = (x = 0, y = 0, worldState = 'dormant') => ({
  tick: 0,
  worldState,
  camera: { previous: { x: 0, y: 0 }, current: { x: 0, y: 0 } },
  player: {
    previous: { x, y },
    current: { x, y },
    width: 24,
    height: 24,
    facing: 'right',
    animation: 'idle',
  },
  entities: [],
});
const context = (nowMs, options = {}) => ({ nowMs, ...options });
const event = (type, seq = 1) => ({ seq, type });

test('the controller starts with the official master expression', () => {
  const controller = createSpiritController();
  assert.deepEqual(controller.update(snapshot(), context(100)), {
    expression: 'happy',
    reaction: null,
  });
});

test('gameplay events select only approved official expressions', () => {
  const controller = createSpiritController();
  controller.enqueue(event('discovery-found'));
  assert.deepEqual(controller.update(snapshot(), context(100)), {
    expression: 'curious',
    reaction: 'discovery-found',
  });
  controller.enqueue(event('player-died', 2));
  assert.deepEqual(controller.update(snapshot(), context(200)), {
    expression: 'sad',
    reaction: 'player-died',
  });
});

test('higher-priority reactions interrupt lower-priority reactions', () => {
  const controller = createSpiritController();
  controller.enqueue(event('checkpoint-reached'));
  controller.update(snapshot(), context(100));
  controller.enqueue(event('player-died', 2));
  assert.equal(controller.update(snapshot(), context(200)).expression, 'sad');
});

test('lower-priority events do not interrupt a critical reaction', () => {
  const controller = createSpiritController();
  controller.enqueue(event('player-died'));
  controller.update(snapshot(), context(100));
  controller.enqueue(event('world-switch-succeeded', 2));
  assert.equal(controller.update(snapshot(), context(200)).expression, 'sad');
});

test('ambient observation evolves after inactivity and resets after movement', () => {
  const controller = createSpiritController();
  controller.update(snapshot(), context(100));
  assert.equal(controller.update(snapshot(), context(5_200)).expression, 'curious');
  assert.equal(controller.update(snapshot(), context(15_200)).expression, 'focused');
  assert.equal(controller.update(snapshot(1), context(15_300)).expression, 'curious');
  assert.equal(controller.update(snapshot(1), context(15_950)).expression, 'happy');
});

test('demanding passages and reduced motion suppress ambient reactions', () => {
  const controller = createSpiritController();
  controller.update(snapshot(), context(100));
  assert.equal(controller.update(snapshot(), context(6_000, { demand: 'focused' })).expression, 'happy');
  assert.equal(controller.update(snapshot(), context(6_100, { reducedMotion: true })).expression, 'happy');
});

test('hidden documents clear pending reactions without replaying them', () => {
  const controller = createSpiritController();
  controller.enqueue(event('discovery-found'));
  assert.equal(controller.update(snapshot(), context(100, { hidden: true })).reaction, null);
  assert.equal(controller.update(snapshot(), context(200)).reaction, null);
});

test('suspended sessions discard events and resume without replaying them', () => {
  const controller = createSpiritController();
  controller.suspend();
  controller.enqueue(event('discovery-found'));
  assert.equal(controller.update(snapshot(), context(100)).reaction, null);
  controller.resume();
  assert.equal(controller.update(snapshot(), context(200)).reaction, null);
});

test('intensity changes reaction duration without changing the selected expression', () => {
  const controller = createSpiritController('discreet');
  controller.enqueue(event('discovery-found'));
  assert.equal(controller.update(snapshot(), context(100)).expression, 'curious');
  assert.equal(controller.update(snapshot(), context(800)).expression, 'happy');
  controller.setIntensity('expressive');
  controller.enqueue(event('discovery-found', 2));
  controller.update(snapshot(), context(900));
  assert.equal(controller.update(snapshot(), context(1_900)).expression, 'curious');
});
