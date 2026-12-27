import { createGrid, random, rect, set, type Grid } from './pixels.ts';
import type { GameSnapshot } from './types.ts';

export type Animation = GameSnapshot['player']['animation'];

export const SPRITE_SIZE = 24;

const INK = '#171A2B';
const CREAM = '#E9E0CC';
const AMBER = '#F0A44B';
const TEAL = '#4D9B91';

// Outline of web/public/brand/mascot/mascot-master.svg, in its coordinates.
const OUTLINE = [
  [128, 28],
  [145, 28],
  [145, 43],
  [160, 43],
  [160, 58],
  [178, 58],
  [178, 74],
  [194, 74],
  [194, 92],
  [207, 92],
  [207, 112],
  [220, 112],
  [220, 130],
  [213, 130],
  [213, 151],
  [204, 151],
  [204, 170],
  [189, 170],
  [189, 188],
  [170, 188],
  [170, 203],
  [149, 203],
  [149, 215],
  [107, 215],
  [107, 206],
  [88, 206],
  [88, 194],
  [68, 194],
  [68, 179],
  [51, 179],
  [51, 162],
  [37, 162],
  [37, 143],
  [27, 143],
  [27, 119],
  [37, 119],
  [37, 99],
  [49, 99],
  [49, 98],
  [64, 98],
  [64, 80],
  [81, 80],
  [81, 64],
  [99, 64],
  [99, 49],
  [128, 49],
];

function insideOutline(x: number, y: number): boolean {
  let inside = false;
  for (let i = 0, j = OUTLINE.length - 1; i < OUTLINE.length; j = i++) {
    const [ax, ay] = OUTLINE[i];
    const [bx, by] = OUTLINE[j];
    if (ay > y !== by > y && x < ((bx - ax) * (y - ay)) / (by - ay) + ax) inside = !inside;
  }
  return inside;
}

interface Pose {
  width: number;
  height: number;
  lean?: number;
  eyes?: number;
  mouth?: boolean;
  /** Pixels of horizontal tearing, for the death animation. */
  glitch?: number;
  particles?: [number, number, string][];
}

function draw({ width, height, lean = 0, eyes = 4, mouth = true, glitch = 0, particles }: Pose) {
  const grid = createGrid(SPRITE_SIZE, SPRITE_SIZE);
  const left = Math.floor((SPRITE_SIZE - width) / 2) + lean;
  const top = SPRITE_SIZE - 1 - height;
  const covered = (x: number, y: number) =>
    x >= 0 &&
    x < width &&
    y >= 0 &&
    y < height &&
    insideOutline(27 + ((x + 0.5) / width) * 193, 28 + ((y + 0.5) / height) * 187);

  for (let y = 0; y < height; y++) {
    for (let x = 0; x < width; x++) {
      if (!covered(x, y)) continue;
      let color = y < height * 0.28 ? '#FFF4D9' : CREAM;
      if (x < width * 0.28 && y > height * 0.35) color = '#F2C98E';
      if (x + y > width * 0.5 + height * 0.82) color = '#A9C4B4';
      const edge = !(
        covered(x + 1, y) &&
        covered(x - 1, y) &&
        covered(x, y + 1) &&
        covered(x, y - 1)
      );
      if (edge) color = y < height * 0.45 ? '#FFF8E8' : x < width / 2 ? '#D99A55' : TEAL;
      set(grid, left + x, top + y, color);
    }
  }

  const center = left + Math.floor(width / 2);
  const face = top + Math.floor(height * 0.4);
  const eyeTop = face + Math.floor((4 - eyes) / 2);
  rect(grid, center - 4, eyeTop, 2, eyes, INK);
  rect(grid, center + 2, eyeTop, 2, eyes, INK);
  if (mouth) {
    rect(grid, center - 2, face + 5, 4, 2, INK);
    rect(grid, center - 1, face + 6, 2, 1, '#F28C79');
  }
  if (glitch) scatter(grid, glitch);
  for (const [x, y, color] of particles ?? []) rect(grid, x, y, 2, 2, color);
  return grid;
}

function scatter(grid: Grid, amount: number): void {
  const next = random(amount * 97);
  const source = [...grid.pixels];
  grid.pixels.fill(null);
  for (let y = 0; y < grid.height; y += 2) {
    const shift = Math.round((next() * 2 - 1) * amount);
    for (let row = y; row < y + 2; row++) {
      for (let x = 0; x < grid.width; x++) {
        const color = source[row * grid.width + x];
        if (color && next() > amount * 0.13) set(grid, x + shift, row, color);
      }
    }
  }
}

function hover(width: number, height: number, phase: number, eyes?: number): Grid {
  const offset = [0, 1, 0, -1][phase % 4];
  return draw({
    width,
    height,
    eyes,
    particles: [
      [0, 7 + offset, AMBER],
      [22, 6 - offset, TEAL],
      [1, 18 - offset, AMBER],
    ],
  });
}

function dash(width: number, height: number, y: number): Grid {
  return draw({
    width,
    height,
    lean: 1,
    particles: [
      [0, y, AMBER],
      [1, y + 7, TEAL],
    ],
  });
}

export const SPIRIT_ANIMATIONS: Record<Animation, { fps: number; loop: boolean; frames: Grid[] }> =
  {
    idle: {
      fps: 6,
      loop: true,
      frames: [hover(16, 16, 0), hover(16, 17, 1), hover(16, 16, 2), hover(16, 15, 3, 1)],
    },
    run: {
      fps: 12,
      loop: true,
      frames: [
        dash(16, 16, 9),
        dash(18, 14, 10),
        dash(16, 16, 8),
        dash(14, 18, 7),
        dash(16, 16, 9),
        dash(18, 14, 11),
      ],
    },
    jump: { fps: 10, loop: false, frames: [hover(13, 20, 0), hover(14, 18, 1)] },
    fall: { fps: 8, loop: true, frames: [hover(14, 18, 2, 3), hover(15, 19, 3, 3)] },
    land: { fps: 16, loop: false, frames: [hover(20, 11, 0, 2), hover(18, 13, 1)] },
    death: {
      fps: 14,
      loop: false,
      frames: [1, 2, 3, 4, 5, 6].map((glitch) =>
        draw({ width: 16, height: 16, eyes: 2, mouth: false, glitch }),
      ),
    },
  };

/** The frame shown `ticks` simulation ticks (at 60 Hz) after the animation started. */
export function frameIndex(animation: Animation, ticks: number): number {
  const { fps, loop, frames } = SPIRIT_ANIMATIONS[animation];
  const index = Math.floor((Math.max(ticks, 0) * fps) / 60);
  return loop ? index % frames.length : Math.min(index, frames.length - 1);
}
