import type { GameSnapshot } from './types.ts';
import type { SpiritExpression } from './spiritController.ts';

export type Animation = GameSnapshot['player']['animation'];

export const SPRITE_SIZE = 24;
export const SPIRIT_ARTWORK_URL = `${import.meta.env.BASE_URL}brand/mascot/mascot-master.svg`;

const EXPRESSION_URLS: Record<SpiritExpression, string> = {
  happy: SPIRIT_ARTWORK_URL,
  curious: `${import.meta.env.BASE_URL}brand/mascot/expressions/mascot-curious.svg`,
  mischievous: `${import.meta.env.BASE_URL}brand/mascot/expressions/mascot-mischievous.svg`,
  sad: `${import.meta.env.BASE_URL}brand/mascot/expressions/mascot-sad.svg`,
  sleepy: `${import.meta.env.BASE_URL}brand/mascot/expressions/mascot-sleepy.svg`,
  focused: `${import.meta.env.BASE_URL}brand/mascot/expressions/mascot-focused.svg`,
};

export type SpiritArtwork = Record<SpiritExpression, HTMLImageElement>;

function loadImage(url: string): Promise<HTMLImageElement> {
  return new Promise((resolve, reject) => {
    const image = new Image();
    image.onload = () => resolve(image);
    image.onerror = () => reject(new Error(`Unable to load official Digital Spirit artwork: ${url}`));
    image.src = url;
    if (image.complete && image.naturalWidth > 0) resolve(image);
  });
}

/** Load only approved brand expression assets; no facial artwork is generated procedurally. */
export async function loadSpiritArtwork(): Promise<SpiritArtwork> {
  const entries = await Promise.all(
    Object.entries(EXPRESSION_URLS).map(async ([expression, url]) => [
      expression,
      await loadImage(url),
    ] as const),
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
