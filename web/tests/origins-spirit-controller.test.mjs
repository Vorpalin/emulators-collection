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
    gaze: { x: 0, y: 0, targetId: null, kind: null },
    pose: 'neutral',
  });
});

test('gameplay events select only approved official expressions', () => {
  const controller = createSpiritController();
  controller.enqueue(event('discovery-found'));
  assert.deepEqual(controller.update(snapshot(), context(100)), {
    expression: 'curious',
    reaction: 'discovery-found',
    gaze: { x: 0, y: 0, targetId: null, kind: null },
    pose: 'neutral',
  });
  controller.enqueue(event('player-died', 2));
  assert.deepEqual(controller.update(snapshot(), context(200)), {
    expression: 'sad',
    reaction: 'player-died',
    gaze: { x: 0, y: 0, targetId: null, kind: null },
    pose: 'neutral',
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
  assert.equal(
    controller.update(snapshot(), context(6_000, { demand: 'focused' })).expression,
    'happy',
  );
  assert.equal(
    controller.update(snapshot(), context(6_100, { reducedMotion: true })).expression,
    'happy',
  );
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

test('gaze selects nearby visible discoveries before environmental targets', () => {
  const controller = createSpiritController();
  const world = snapshot();
  world.entities = [
    {
      id: 'hazard',
      type: 'spikes',
      assetId: 'spikes',
      activeIn: 'both',
      x: 38,
      y: 50,
      width: 16,
      height: 8,
    },
    {
      id: 'fragment-near',
      type: 'discovery',
      assetId: 'discovery',
      activeIn: 'both',
      x: 74,
      y: 0,
      width: 12,
      height: 12,
      hintable: true,
    },
  ];
  const presentation = controller.update(
    world,
    context(100, {
      viewport: { x: 0, y: 0, width: 320, height: 180 },
    }),
  );
  assert.equal(presentation.gaze.targetId, 'fragment-near');
  assert.equal(presentation.gaze.kind, 'discovery');
  const settled = controller.update(
    world,
    context(300, {
      viewport: { x: 0, y: 0, width: 320, height: 180 },
    }),
  );
  assert.equal(settled.gaze.x, 1);
});

test('gaze ignores collected, inactive, off-screen and occluded discoveries', () => {
  const controller = createSpiritController();
  const world = snapshot();
  world.entities = [
    {
      id: 'collected',
      type: 'discovery',
      assetId: 'discovery',
      activeIn: 'both',
      x: 30,
      y: 0,
      width: 12,
      height: 12,
      collected: true,
    },
    {
      id: 'inactive',
      type: 'discovery',
      assetId: 'discovery',
      activeIn: 'awake',
      x: 30,
      y: 0,
      width: 12,
      height: 12,
    },
    {
      id: 'behind-wall',
      type: 'discovery',
      assetId: 'discovery',
      activeIn: 'both',
      x: 60,
      y: 0,
      width: 12,
      height: 12,
      hintable: true,
    },
    {
      id: 'wall',
      type: 'solid',
      assetId: 'solid',
      activeIn: 'both',
      x: 24,
      y: -10,
      width: 12,
      height: 40,
    },
    {
      id: 'off-screen',
      type: 'discovery',
      assetId: 'discovery',
      activeIn: 'both',
      x: 500,
      y: 0,
      width: 12,
      height: 12,
    },
  ];
  const presentation = controller.update(
    world,
    context(100, {
      viewport: { x: 0, y: 0, width: 320, height: 180 },
    }),
  );
  assert.equal(presentation.gaze.targetId, null);
  assert.equal(presentation.gaze.kind, null);
});

test('gaze holds a target to avoid rapid switching and blends toward it', () => {
  const controller = createSpiritController();
  const world = snapshot();
  world.entities = [
    {
      id: 'first',
      type: 'discovery',
      assetId: 'discovery',
      activeIn: 'both',
      x: 60,
      y: 0,
      width: 12,
      height: 12,
      hintable: true,
    },
  ];
  const first = controller.update(world, context(100));
  assert.equal(first.gaze.targetId, 'first');
  assert.equal(first.gaze.x, 0);
  const moved = snapshot();
  moved.entities = [
    ...world.entities,
    {
      id: 'second',
      type: 'discovery',
      assetId: 'discovery',
      activeIn: 'both',
      x: 48,
      y: 0,
      width: 12,
      height: 12,
      hintable: true,
    },
  ];
  const held = controller.update(moved, context(200));
  assert.equal(held.gaze.targetId, 'first');
  const transitioned = controller.update(moved, context(2_100));
  assert.equal(transitioned.gaze.targetId, 'second');
  assert.ok(transitioned.gaze.x > 0 && transitioned.gaze.x < 1);
  assert.equal(controller.update(moved, context(2_300)).gaze.x, 1);
});

test('direct player eye contact happens only once after prolonged inactivity', () => {
  const controller = createSpiritController();
  assert.equal(controller.update(snapshot(), context(100)).gaze.kind, null);
  assert.equal(controller.update(snapshot(), context(20_000)).gaze.kind, null);
  assert.equal(controller.update(snapshot(), context(31_000)).gaze.kind, 'player');
  assert.equal(controller.update(snapshot(), context(31_500)).gaze.kind, 'player');
  assert.equal(controller.update(snapshot(), context(40_000)).gaze.kind, null);
  assert.equal(controller.update(snapshot(1), context(40_100)).gaze.kind, null);
});

test('reduced motion and demanding passages suppress gaze motion', () => {
  const controller = createSpiritController();
  const world = snapshot();
  world.entities = [
    {
      id: 'fragment',
      type: 'discovery',
      assetId: 'discovery',
      activeIn: 'both',
      x: 60,
      y: 0,
      width: 12,
      height: 12,
      hintable: true,
    },
  ];
  assert.equal(controller.update(world, context(100, { reducedMotion: true })).gaze.kind, null);
  const focused = controller.update(world, context(200, { demand: 'focused' }));
  assert.equal(focused.gaze.kind, null);
  assert.equal(focused.gaze.x, 0);
});

test('a just-collected discovery remains the focus of its discovery reaction', () => {
  const controller = createSpiritController();
  const world = snapshot();
  world.entities = [
    {
      id: 'fragment-1',
      type: 'discovery',
      assetId: 'discovery',
      activeIn: 'both',
      x: 60,
      y: 0,
      width: 12,
      height: 12,
      collected: true,
    },
  ];
  controller.enqueue({ ...event('discovery-found'), entityId: 'fragment-1' });
  const presentation = controller.update(world, context(100));
  assert.equal(presentation.reaction, 'discovery-found');
  assert.equal(presentation.gaze.targetId, 'fragment-1');
});

test('a gaze target is released immediately when it disappears or becomes invalid', () => {
  const controller = createSpiritController();
  const world = snapshot();
  world.entities = [
    {
      id: 'fragment-1',
      type: 'discovery',
      assetId: 'discovery',
      activeIn: 'both',
      x: 60,
      y: 0,
      width: 12,
      height: 12,
      hintable: true,
    },
  ];
  controller.update(world, context(100));
  const disappeared = controller.update(snapshot(), context(200));
  assert.equal(disappeared.gaze.targetId, null);
  assert.equal(disappeared.gaze.kind, null);
  assert.equal(controller.update(snapshot(), context(500)).gaze.x, 0);
});

test('undesignated discoveries are never used as ambient gaze hints', () => {
  const controller = createSpiritController();
  const world = snapshot();
  world.entities = [
    {
      id: 'secret',
      type: 'discovery',
      assetId: 'discovery',
      activeIn: 'both',
      x: 30,
      y: 0,
      width: 12,
      height: 12,
    },
  ];
  assert.equal(controller.update(world, context(100)).gaze.targetId, null);
});

test('the Spirit occasionally glances at a secondary target, then returns to priority', () => {
  const controller = createSpiritController();
  const world = snapshot();
  world.entities = [
    {
      id: 'primary-fragment',
      type: 'discovery',
      assetId: 'discovery',
      activeIn: 'both',
      x: 60,
      y: 0,
      width: 12,
      height: 12,
      hintable: true,
    },
    {
      id: 'secondary-portal',
      type: 'exit',
      assetId: 'exit',
      activeIn: 'both',
      x: 120,
      y: 0,
      width: 24,
      height: 32,
    },
  ];

  assert.equal(controller.update(world, context(100)).gaze.targetId, 'primary-fragment');
  assert.equal(controller.update(world, context(3_400)).gaze.targetId, 'secondary-portal');
  assert.equal(controller.update(world, context(3_700)).gaze.targetId, 'secondary-portal');
  assert.equal(controller.update(world, context(4_200)).gaze.targetId, 'primary-fragment');
  assert.equal(controller.update(world, context(9_000)).gaze.targetId, 'primary-fragment');
});

test('a gameplay discovery interrupts a rare direct player glance', () => {
  const controller = createSpiritController();
  const world = snapshot();
  world.entities = [
    {
      id: 'fragment-1',
      type: 'discovery',
      assetId: 'discovery',
      activeIn: 'both',
      x: 60,
      y: 0,
      width: 12,
      height: 12,
      hintable: true,
    },
  ];

  controller.update(world, context(100));
  assert.equal(controller.update(world, context(31_000)).gaze.kind, 'player');
  controller.enqueue({ ...event('discovery-found', 2), entityId: 'fragment-1' });
  const reaction = controller.update(world, context(31_500));
  assert.equal(reaction.reaction, 'discovery-found');
  assert.equal(reaction.gaze.targetId, 'fragment-1');
});

test('official poses follow observation, celebration and long-idle context', () => {
  const controller = createSpiritController();
  const world = snapshot();
  assert.equal(controller.update(world, context(100)).pose, 'neutral');

  world.entities = [
    {
      id: 'fragment',
      type: 'discovery',
      assetId: 'discovery',
      activeIn: 'both',
      x: 60,
      y: 0,
      width: 12,
      height: 12,
      hintable: true,
    },
  ];
  const observing = controller.update(world, context(200));
  assert.equal(observing.gaze.kind, 'discovery');
  assert.equal(observing.pose, 'neutral');

  world.player.animation = 'run';
  assert.equal(controller.update(world, context(250)).pose, 'exploring');

  controller.enqueue(event('checkpoint-reached', 2));
  assert.equal(controller.update(snapshot(), context(300)).pose, 'celebrating');

  const resting = createSpiritController();
  resting.update(snapshot(), context(100));
  assert.equal(resting.update(snapshot(), context(15_100)).pose, 'resting');
  assert.equal(
    resting.update(snapshot(), context(15_200, { reducedMotion: true })).pose,
    'resting',
  );
});
