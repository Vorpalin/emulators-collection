import type { Grid } from './pixels.ts';
import { PALETTES, TILE, createScenery } from './scenery.ts';
import {
  SPRITE_SIZE,
  getSpiritPoseTransform,
  interpolateSpiritPose,
  loadSpiritArtwork,
  verticalOffset,
} from './spirit.ts';
import { createSpiritController, type SpiritIntensity } from './spiritController.ts';
import type { SpiritPose } from './spirit.ts';
import type { GameEvent } from './types.ts';
import type { EntitySnapshot, GameSnapshot, Point, WorldState } from './types.ts';

/** World switch transition: 120 ms. */
const SWITCH_TICKS = 7;

function interpolate(previous: Point, current: Point, alpha: number): Point {
  return {
    x: previous.x + (current.x - previous.x) * alpha,
    y: previous.y + (current.y - previous.y) * alpha,
  };
}

function toCanvas(grid: Grid): HTMLCanvasElement {
  const canvas = document.createElement('canvas');
  canvas.width = grid.width;
  canvas.height = grid.height;
  const context = canvas.getContext('2d')!;
  grid.pixels.forEach((color, index) => {
    if (!color) return;
    context.fillStyle = color;
    context.fillRect(index % grid.width, Math.floor(index / grid.width), 1, 1);
  });
  return canvas;
}

function bake(world: WorldState) {
  const scenery = createScenery(world);
  return {
    fill: scenery.fill.map(toCanvas),
    top: scenery.top.map(toCanvas),
    ledge: toCanvas(scenery.ledge),
    spikes: toCanvas(scenery.spikes),
    corrupted: toCanvas(scenery.corrupted),
    fragment: toCanvas(scenery.fragment),
    checkpoint: toCanvas(scenery.checkpoint),
    portal: toCanvas(scenery.portal),
    far: toCanvas(scenery.far),
    near: toCanvas(scenery.near),
    sparks: toCanvas(scenery.sparks),
  };
}

const prefersReducedMotion = () => window.matchMedia('(prefers-reduced-motion: reduce)').matches;

export function createRenderer(
  context: CanvasRenderingContext2D,
  reducedMotion: () => boolean = prefersReducedMotion,
) {
  const { width, height } = context.canvas;
  const art = { dormant: bake('dormant'), awake: bake('awake') };
  let spiritArtwork: Awaited<ReturnType<typeof loadSpiritArtwork>> | null = null;
  const spiritController = createSpiritController();
  let intensity: SpiritIntensity = 'normal';
  const motionScale: Record<SpiritIntensity, number> = {
    discreet: 0.6,
    normal: 1,
    expressive: 1.15,
  };
  const spiritReady = loadSpiritArtwork().then((artwork) => {
    spiritArtwork = artwork;
  });
  context.imageSmoothingEnabled = false;

  let world: WorldState | null = null;
  let transitionFrom: WorldState = 'dormant';
  let switchedAt = -SWITCH_TICKS;
  let animation = '';
  let animationStart = 0;
  let animationStartedAt = 0;
  let currentPose: SpiritPose = 'neutral';
  let poseFrom = getSpiritPoseTransform('neutral');
  let poseTarget = getSpiritPoseTransform('neutral');
  let poseChangedAt = 0;

  /** Repeats an image over a rectangle, cropping the last row and column. */
  function tile(images: HTMLCanvasElement[], x: number, y: number, w: number, h: number) {
    for (let row = 0; row < h; row += TILE) {
      for (let column = 0; column < w; column += TILE) {
        const image = images[(column / TILE + (row / TILE) * 3) % images.length];
        const cropW = Math.min(TILE, w - column);
        const cropH = Math.min(TILE, h - row);
        context.drawImage(image, 0, 0, cropW, cropH, x + column, y + row, cropW, cropH);
      }
    }
  }

  function outline(x: number, y: number, w: number, h: number, color: string) {
    context.strokeStyle = color;
    context.setLineDash([3, 3]);
    context.strokeRect(x + 0.5, y + 0.5, w - 1, h - 1);
    context.setLineDash([]);
  }

  function centered(image: HTMLCanvasElement, entity: EntitySnapshot, x: number, y: number) {
    context.drawImage(
      image,
      x + Math.round((entity.width - image.width) / 2),
      y + entity.height - image.height,
    );
  }

  function drawEntity(entity: EntitySnapshot, state: WorldState, x: number, y: number) {
    const images = art[state];
    const active = entity.activeIn === 'both' || entity.activeIn === state;
    const { width: w, height: h } = entity;

    switch (entity.type) {
      case 'discovery':
        if (!entity.collected) centered(images.fragment, entity, x, y - 2);
        break;
      case 'checkpoint':
        centered(images.checkpoint, entity, x, y);
        break;
      case 'exit':
        centered(images.portal, entity, x, y);
        break;
      case 'spikes':
        if (active) tile([images.spikes], x, y, w, h);
        else outline(x, y, w, h, PALETTES[state].edge);
        break;
      case 'corrupted':
        // Jagged when it is a hazard, a plain block when it is safe to stand on.
        if (active) tile(images.fill, x, y, w, h);
        else tile([images.corrupted], x, y, w, h);
        break;
      default:
        if (!active) outline(x, y, w, h, PALETTES[state].edge);
        else if (entity.type === 'one-way') tile([images.ledge], x, y, w, h);
        else {
          tile(images.top, x, y, w, Math.min(h, TILE));
          if (h > TILE) tile(images.fill, x, y + TILE, w, h - TILE);
        }
    }
  }

  /**
   * Small ASCII signatures reinforce object identity without replacing the
   * pixel-art sprites or changing collision/readability cues.
   */
  function drawAsciiSignature(entity: EntitySnapshot, x: number, y: number, tick: number) {
    if (reducedMotion()) return;
    const signatures: Partial<Record<string, { rows: string[]; color: string }>> = {
      discovery: { rows: ['. * .', ' /|\\ ', '. * .'], color: '#E9E0CC' },
      checkpoint: { rows: ['  +  ', ' <+> ', '  +  '], color: '#4D9B91' },
      exit: { rows: [' /==\\ ', '<|<>|>', ' \\==/ '], color: '#3FE0FF' },
      corrupted: { rows: ['! # !', ' #!# ', '! # !'], color: '#FF4D8D' },
    };
    const signature = signatures[entity.type];
    if (!signature || (entity.type === 'discovery' && entity.collected)) return;

    const pulse = 0.72 + Math.sin(tick * 0.08 + entity.x * 0.03) * 0.12;
    context.save();
    context.globalAlpha = pulse;
    context.fillStyle = signature.color;
    context.font = '5px monospace';
    context.textAlign = 'center';
    context.textBaseline = 'middle';
    const centerX = Math.round(x + entity.width / 2);
    const top = Math.round(y - 12);
    signature.rows.forEach((line, index) => {
      context.fillText(line, centerX, top + index * 5);
    });
    context.restore();
  }

  function drawBackground(state: WorldState, camera: Point, tick: number) {
    const [top, bottom] = PALETTES[state].sky;
    const sky = context.createLinearGradient(0, 0, 0, height);
    sky.addColorStop(0, top);
    sky.addColorStop(1, bottom);
    context.fillStyle = sky;
    context.fillRect(0, 0, width, height);

    const layer = (image: HTMLCanvasElement, speed: number, fall: number) => {
      const x = -(Math.floor(camera.x * speed) % image.width);
      const y = fall % image.height;
      for (const offset of [0, image.width]) {
        context.drawImage(image, x + offset, y);
        if (fall) context.drawImage(image, x + offset, y - image.height);
      }
    };
    const still = state === 'dormant' || reducedMotion();
    layer(art[state].sparks, 0.1, still ? 0 : Math.floor(tick / 3));
    layer(art[state].far, 0.2, 0);
    layer(art[state].near, 0.4, 0);

    const void_ = context.createLinearGradient(0, 112, 0, height);
    void_.addColorStop(0, 'rgba(5, 5, 12, 0)');
    void_.addColorStop(0.35, 'rgba(5, 5, 12, 0.95)');
    context.fillStyle = void_;
    context.fillRect(0, 112, width, height - 112);
  }

  /**
   * Reassembles the new world from a sparse field of ASCII glyphs. The glyphs
   * converge over the existing background, behind gameplay objects, so they
   * never obscure collision silhouettes or the player.
   */
  function drawAsciiWorldTransition(age: number, from: WorldState, to: WorldState) {
    const progress = Math.max(0, Math.min(1, age / (SWITCH_TICKS - 1)));
    const palette = PALETTES[to];
    const glyphs = ['0', '1', '<', '>', '/', '\\', '|', '.', ':', '*', '+', '#'];
    context.save();
    context.font = '7px monospace';
    context.textAlign = 'center';
    context.textBaseline = 'middle';
    context.fillStyle = palette.edge;

    for (let index = 0; index < 18; index++) {
      // Fixed positions make the transition deterministic for screenshots.
      const column = (index * 7 + 3) % 20;
      const row = (index * 5 + 1) % 7;
      const targetX = 12 + column * 15;
      const targetY = 12 + row * 17;
      const direction = index % 2 === 0 ? 1 : -1;
      const drift = (1 - progress) * (8 + (index % 4) * 2) * direction;
      const verticalDrift = (1 - progress) * (index % 3 - 1) * 5;
      const envelope = Math.min(1, (1 - progress) * 2.4 + 0.18);
      const character = glyphs[(index + age + (from === 'dormant' ? 0 : 3)) % glyphs.length];

      // A restrained two-tone trace hints at the state being left behind.
      context.globalAlpha = envelope * 0.58;
      context.fillStyle = PALETTES[from].edge;
      context.fillText(character, targetX + drift * 0.45, targetY + verticalDrift);
      context.globalAlpha = envelope;
      context.fillStyle = palette.edge;
      context.fillText(character, targetX + drift, targetY + verticalDrift);
    }
    context.restore();
  }

  /** Shifts a few horizontal slices: no flash, and nothing with reduced motion. */
  function glitch(age: number) {
    const amount = SWITCH_TICKS - age;
    for (let y = (age * 13) % 23; y < height; y += 23) {
      const shift = y % 2 ? amount : -amount;
      context.drawImage(context.canvas, 0, y, width, 5, shift, y, width, 5);
    }
  }

  return {
    ready: spiritReady,
    setIntensity(next: SpiritIntensity) {
      intensity = next;
      spiritController.setIntensity(next);
    },
    onEvent(event: GameEvent) {
      spiritController.enqueue(event);
    },
    suspend() {
      spiritController.suspend();
    },
    resume() {
      spiritController.resume();
    },
    draw(snapshot: GameSnapshot, alpha: number) {
      const { player, tick, worldState } = snapshot;
      // The tick goes back to zero when a save is loaded.
      if (tick < animationStart || tick < switchedAt) {
        animation = '';
        switchedAt = -SWITCH_TICKS;
        transitionFrom = worldState;
      }
      if (world !== null && world !== worldState) {
        transitionFrom = world;
        switchedAt = tick;
      }
      world = worldState;
      if (animation !== player.animation) {
        animation = player.animation;
        animationStart = tick;
        animationStartedAt = performance.now();
      }

      const camera = interpolate(snapshot.camera.previous, snapshot.camera.current, alpha);
      const cameraX = Math.round(camera.x);
      const cameraY = Math.round(camera.y);
      drawBackground(worldState, camera, tick);

      const transitionAge = tick - switchedAt;
      if (transitionAge >= 0 && transitionAge < SWITCH_TICKS && !reducedMotion()) {
        drawAsciiWorldTransition(transitionAge, transitionFrom, worldState);
      }

      for (const entity of snapshot.entities) {
        const x = Math.round(entity.x) - cameraX;
        const y = Math.round(entity.y) - cameraY;
        // Sprites may be a little larger than their box.
        if (x + entity.width < -TILE || x > width + TILE) continue;
        drawEntity(entity, worldState, x, y);
        drawAsciiSignature(entity, x, y, tick);
      }

      const position = interpolate(player.previous, player.current, alpha);
      const x = Math.round(position.x + player.width / 2) - cameraX - SPRITE_SIZE / 2;
      const motionReduced = reducedMotion();
      const elapsed = Math.max(0, performance.now() - animationStartedAt);
      const y =
        Math.round(position.y) -
        cameraY +
        player.height -
        SPRITE_SIZE +
        1 +
        (motionReduced ? 0 : verticalOffset(player.animation, elapsed) * motionScale[intensity]);
      // Keep the official artwork front-facing: mirroring would reverse its
      // asymmetrical brand shading and particle composition.
      const nowMs = performance.now();
      const presentation = spiritController.update(snapshot, {
        nowMs,
        hidden: document.hidden,
        reducedMotion: motionReduced,
        viewport: { x: cameraX, y: cameraY, width, height },
      });
      if (presentation.pose !== currentPose) {
        poseFrom = motionReduced
          ? getSpiritPoseTransform(presentation.pose)
          : interpolateSpiritPose(
              poseFrom,
              poseTarget,
              Math.min(1, Math.max(0, nowMs - poseChangedAt) / 240),
            );
        currentPose = presentation.pose;
        poseTarget = getSpiritPoseTransform(presentation.pose);
        poseChangedAt = nowMs;
      }
      const pose = motionReduced
        ? poseTarget
        : interpolateSpiritPose(
            poseFrom,
            poseTarget,
            Math.min(1, Math.max(0, nowMs - poseChangedAt) / 240),
          );
      const expressionArtwork = spiritArtwork?.[presentation.expression];
      if (expressionArtwork?.complete && expressionArtwork.naturalWidth > 0) {
        context.save();
        context.translate(x + SPRITE_SIZE / 2 + pose.x, y + SPRITE_SIZE / 2 + pose.y);
        context.rotate(pose.rotation);
        context.scale(pose.scaleX, pose.scaleY);
        context.translate(-x - SPRITE_SIZE / 2, -y - SPRITE_SIZE / 2);
        context.drawImage(expressionArtwork, x, y, SPRITE_SIZE, SPRITE_SIZE);
        if (!motionReduced && presentation.gaze.kind !== null) {
          // Tiny cream glints move within the official dark eye shapes. The
          // mascot silhouette, eye shape and facial artwork remain untouched.
          context.fillStyle = 'rgba(255, 248, 232, 0.72)';
          const eyeX = [9, 15];
          for (const centerX of eyeX) {
            context.fillRect(
              x + centerX + presentation.gaze.x * 0.32,
              y + 11.4 + presentation.gaze.y * 0.38,
              0.62,
              0.62,
            );
          }
        }
        context.restore();
      }

      const age = tick - switchedAt;
      if (age >= 0 && age < SWITCH_TICKS && !reducedMotion()) glitch(age);
    },
  };
}
