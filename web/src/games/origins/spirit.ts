import type { GameSnapshot } from './types.ts';
import type { SpiritExpression } from './spiritController.ts';

export type Animation = GameSnapshot['player']['animation'];
export type SpiritPose = 'neutral' | 'exploring' | 'celebrating' | 'resting';

export interface SpiritPoseTransform {
  x: number;
  y: number;
  rotation: number;
  scaleX: number;
  scaleY: number;
}

const POSE_TRANSFORMS: Record<SpiritPose, SpiritPoseTransform> = {
  neutral: { x: 0, y: 0, rotation: 0, scaleX: 1, scaleY: 1 },
  exploring: {
    x: 0.36,
    y: -0.24,
    rotation: (-6 * Math.PI) / 180,
    scaleX: 0.98,
    scaleY: 0.98,
  },
  celebrating: {
    x: 0,
    y: -0.6,
    rotation: (4 * Math.PI) / 180,
    scaleX: 1.035,
    scaleY: 1.035,
  },
  resting: {
    x: 0,
    y: 0.84,
    rotation: (-7 * Math.PI) / 180,
    scaleX: 0.94,
    scaleY: 0.97,
  },
};

export function getSpiritPoseTransform(pose: SpiritPose): SpiritPoseTransform {
  return { ...POSE_TRANSFORMS[pose] };
}

export function interpolateSpiritPose(
  from: SpiritPoseTransform,
  to: SpiritPoseTransform,
  progress: number,
): SpiritPoseTransform {
  const t = Math.max(0, Math.min(1, progress));
  const eased = t * t * (3 - 2 * t);
  return {
    x: from.x + (to.x - from.x) * eased,
    y: from.y + (to.y - from.y) * eased,
    rotation: from.rotation + (to.rotation - from.rotation) * eased,
    scaleX: from.scaleX + (to.scaleX - from.scaleX) * eased,
    scaleY: from.scaleY + (to.scaleY - from.scaleY) * eased,
  };
}

export const SPRITE_SIZE = 24;
const BASE_URL = import.meta.env?.BASE_URL ?? '/';
export const SPIRIT_ARTWORK_URL = `${BASE_URL}brand/mascot/mascot-master.svg`;

const EXPRESSION_URLS: Record<SpiritExpression, string> = {
  happy: SPIRIT_ARTWORK_URL,
  curious: `${BASE_URL}brand/mascot/expressions/mascot-curious.svg`,
  mischievous: `${BASE_URL}brand/mascot/expressions/mascot-mischievous.svg`,
  sad: `${BASE_URL}brand/mascot/expressions/mascot-sad.svg`,
  sleepy: `${BASE_URL}brand/mascot/expressions/mascot-sleepy.svg`,
  focused: `${BASE_URL}brand/mascot/expressions/mascot-focused.svg`,
};

export type SpiritArtwork = Record<SpiritExpression, HTMLImageElement>;

function loadImage(url: string): Promise<HTMLImageElement> {
  return new Promise((resolve, reject) => {
    const image = new Image();
    image.onload = () => resolve(image);
    image.onerror = () =>
      reject(new Error(`Unable to load official Digital Spirit artwork: ${url}`));
    image.src = url;
    if (image.complete && image.naturalWidth > 0) resolve(image);
  });
}

/** Load only approved brand expression assets; no facial artwork is generated procedurally. */
export async function loadSpiritArtwork(): Promise<SpiritArtwork> {
  const entries = await Promise.all(
    Object.entries(EXPRESSION_URLS).map(
      async ([expression, url]) => [expression, await loadImage(url)] as const,
    ),
  );
  return Object.fromEntries(entries) as SpiritArtwork;
}

/** Locomotion is presentation-only and never changes the approved artwork. */
export function verticalOffset(animation: Animation, elapsedMs: number): number {
  const phase = Math.max(0, elapsedMs) / 1000;
  switch (animation) {
    case 'idle':
      return Math.sin(phase * Math.PI * 1.2) * 0.6;
    case 'run':
      return Math.abs(Math.sin(phase * Math.PI * 6)) * -0.8;
    case 'jump':
      return -0.5;
    case 'fall':
      return 0.5;
    case 'land':
    case 'death':
      return 0;
  }
}
