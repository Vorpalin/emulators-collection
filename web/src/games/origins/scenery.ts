import { createGrid, ellipse, fill, random, rect, set, type Grid } from './pixels.ts';
import type { WorldState } from './types.ts';

export const TILE = 16;

const HAZARD = '#FF4D8D';
const VIOLET = '#8B5CF6';
const CYAN = '#3FE0FF';
const AMBER = '#F0A44B';
const HIGHLIGHT = '#F4F7FF';

export const PALETTES = {
  dormant: {
    base: '#27235A',
    dark: '#1A1840',
    edge: VIOLET,
    line: '#3B357F',
    sky: ['#07070F', '#181234'],
    far: '#1B1640',
    near: '#241D52',
    window: '#6E55C8',
    spark: VIOLET,
  },
  awake: {
    base: '#1B3F9E',
    dark: '#132A6B',
    edge: CYAN,
    line: '#2F6BFF',
    sky: ['#0A0E26', '#142C56'],
    far: '#173A6E',
    near: '#1D4C86',
    window: CYAN,
    spark: '#2B8FB0',
  },
};

function block(world: WorldState, seed: number, surface: boolean): Grid {
  const { base, dark, edge, line } = PALETTES[world];
  const next = random(seed);
  const grid = createGrid(TILE, TILE);
  rect(grid, 0, 0, TILE, TILE, base);
  rect(grid, 0, 15, TILE, 1, dark);
  rect(grid, 15, 0, 1, TILE, dark);
  // A circuit trace.
  const x = 2 + Math.floor(next() * 5);
  const y = 6 + Math.floor(next() * 4);
  rect(grid, x, y, 7, 1, line);
  rect(grid, x + 6, y, 1, 5, line);
  rect(grid, x - 1, y - 1, 2, 2, world === 'awake' ? edge : line);
  if (surface) {
    rect(grid, 0, 0, TILE, 2, edge);
    rect(grid, 0, 2, TILE, 1, line);
    for (let dot = 1; dot < TILE; dot += 5) set(grid, dot, 3, edge);
  }
  return grid;
}

function ledge(world: WorldState): Grid {
  const { base, dark, edge } = PALETTES[world];
  const grid = createGrid(TILE, TILE);
  rect(grid, 0, 0, TILE, 2, edge);
  rect(grid, 0, 2, TILE, 2, base);
  rect(grid, 2, 4, 4, 2, dark);
  rect(grid, 10, 4, 4, 2, dark);
  return grid;
}

function spikes(): Grid {
  const grid = createGrid(TILE, 8);
  for (const start of [0, 8]) {
    fill(grid, HAZARD, (x, y) => Math.abs(x - start - 4) <= (y / 8) * 4);
    rect(grid, start + 3, 2, 1, 5, '#FFD0E1');
  }
  return grid;
}

function corrupted(): Grid {
  const next = random(3);
  const grid = createGrid(TILE, TILE);
  rect(grid, 0, 0, TILE, TILE, '#3A0F33');
  for (let i = 0; i < 18; i++) {
    const x = Math.floor(next() * 13);
    const y = Math.floor(next() * 15);
    rect(grid, x, y, 1 + Math.floor(next() * 3), 1, next() < 0.6 ? HAZARD : VIOLET);
  }
  for (let start = 0; start < TILE; start += 4) {
    rect(grid, start, 0, 3, 1, HAZARD);
    set(grid, start + 1, 1, HAZARD);
  }
  return grid;
}

function fragment(): Grid {
  const grid = createGrid(16, 16);
  const diamond = (radius: number) => (x: number, y: number) =>
    Math.abs(x - 8) + Math.abs(y - 8) <= radius;
  fill(grid, AMBER, diamond(7));
  fill(grid, HIGHLIGHT, diamond(3.5));
  return grid;
}

function checkpoint(): Grid {
  const grid = createGrid(16, 32);
  rect(grid, 6, 12, 4, 18, '#4A4670');
  rect(grid, 2, 29, 12, 3, '#6E6A9A');
  fill(grid, AMBER, (x, y) => Math.abs(x - 8) + Math.abs(y - 7) <= 7);
  fill(grid, HIGHLIGHT, (x, y) => Math.abs(x - 8) + Math.abs(y - 7) <= 3);
  return grid;
}

function portal(): Grid {
  const grid = createGrid(24, 32);
  ellipse(grid, 12, 16, 10, 15, VIOLET);
  ellipse(grid, 12, 16, 8, 13, '#2F6BFF');
  ellipse(grid, 12, 16, 5, 9, CYAN);
  ellipse(grid, 12, 16, 3, 5, HIGHLIGHT);
  return grid;
}

/** Towers of data with a dark void under the level, repeated horizontally. */
function skyline(world: WorldState, layer: 'far' | 'near'): Grid {
  const palette = PALETTES[world];
  const next = random(layer === 'far' ? 7 : 19);
  const grid = createGrid(320, 180);
  const lowest = layer === 'far' ? 60 : 100;
  for (let x = 0; x < 320;) {
    const width = (layer === 'far' ? 14 : 20) + Math.floor(next() * 16);
    const top = lowest + Math.floor(next() * 45);
    rect(grid, x, top, width - 3, 180 - top, palette[layer]);
    rect(grid, x + 3, top - 3, width - 11, 3, palette[layer]);
    for (let row = top + 5; row < 150; row += 9) {
      for (let column = x + 3; column < x + width - 6; column += 6) {
        if (next() < (world === 'awake' ? 0.3 : 0.07))
          rect(grid, column, row, 2, 3, palette.window);
      }
    }
    x += width + Math.floor(next() * 8);
  }
  return grid;
}

/** Still particles in the dormant world, falling data streams in the awake one. */
function sparks(world: WorldState): Grid {
  const next = random(world === 'awake' ? 31 : 11);
  const grid = createGrid(320, 180);
  for (let i = 0; i < (world === 'awake' ? 70 : 45); i++) {
    const x = Math.floor(next() * 320);
    const y = Math.floor(next() * 100);
    const length = world === 'awake' ? 3 + Math.floor(next() * 7) : 1;
    rect(grid, x, y, 1, length, PALETTES[world].spark);
  }
  return grid;
}

export function createScenery(world: WorldState) {
  return {
    fill: [1, 2, 3, 4].map((seed) => block(world, seed * 7919, false)),
    top: [1, 2, 3, 4].map((seed) => block(world, seed * 104729, true)),
    ledge: ledge(world),
    spikes: spikes(),
    corrupted: corrupted(),
    fragment: fragment(),
    checkpoint: checkpoint(),
    portal: portal(),
    far: skyline(world, 'far'),
    near: skyline(world, 'near'),
    sparks: sparks(world),
  };
}
