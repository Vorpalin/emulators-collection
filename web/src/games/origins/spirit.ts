import type { GameSnapshot } from './types.ts';

export type Animation = GameSnapshot['player']['animation'];

export const SPRITE_SIZE = 24;

/**
 * Origins uses the official PortalByte master artwork as its character source.
 * Do not reconstruct the mascot from a hand-authored outline or recolour it here.
 */
export const SPIRIT_ARTWORK_URL = `${import.meta.env.BASE_URL}brand/mascot/mascot-master.svg`;

export interface SpiritArtwork {
  master: HTMLImageElement;
}

/** Load the authoritative SVG before the game session starts rendering. */
export function loadSpiritArtwork(): Promise<SpiritArtwork> {
  return new Promise((resolve, reject) => {
    const image = new Image();
    image.onload = () => resolve({ master: image });
    image.onerror = () => reject(new Error(`Unable to load official Digital Spirit artwork: ${SPIRIT_ARTWORK_URL}`));
    image.src = SPIRIT_ARTWORK_URL;
    if (image.complete && image.naturalWidth > 0) resolve({ master: image });
  });
}

/**
 * Player locomotion is presentation-only: it selects a restrained vertical
 * offset while the approved SVG keeps its exact silhouette and facial design.
 */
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
      return 0;
    case 'death':
      return 0;
  }
}
