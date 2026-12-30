import { drawAsciiWorld } from './asciiWorld.ts';
import { PALETTES } from './scenery.ts';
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
import type { GameSnapshot, Point, WorldState } from './types.ts';

/** World switch transition: 120 ms. */
const SWITCH_TICKS = 7;

function interpolate(previous: Point, current: Point, alpha: number): Point {
  return {
    x: previous.x + (current.x - previous.x) * alpha,
    y: previous.y + (current.y - previous.y) * alpha,
  };
}

const prefersReducedMotion = () => window.matchMedia('(prefers-reduced-motion: reduce)').matches;

export function createRenderer(
  context: CanvasRenderingContext2D,
  reducedMotion: () => boolean = prefersReducedMotion,
) {
  const { width, height } = context.canvas;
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
      const verticalDrift = (1 - progress) * ((index % 3) - 1) * 5;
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
      drawAsciiWorld(context, snapshot, { x: cameraX, y: cameraY }, reducedMotion());

      const transitionAge = tick - switchedAt;
      if (transitionAge >= 0 && transitionAge < SWITCH_TICKS && !reducedMotion()) {
        drawAsciiWorldTransition(transitionAge, transitionFrom, worldState);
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
