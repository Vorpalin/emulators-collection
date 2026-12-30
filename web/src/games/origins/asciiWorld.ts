import { PALETTES } from './scenery.ts';
import type { EntitySnapshot, GameSnapshot, Point, WorldState } from './types.ts';

/** Character-cell dimensions in the 320 × 180 logical viewport. */
export const ASCII_CELL_WIDTH = 6;
export const ASCII_CELL_HEIGHT = 8;
export const ASCII_COLUMNS = Math.ceil(320 / ASCII_CELL_WIDTH);
export const ASCII_ROWS = Math.ceil(180 / ASCII_CELL_HEIGHT);

interface Cell {
  glyph: string;
  color: string;
  alpha: number;
}

type CellGrid = (Cell | null)[][];

function hash(x: number, y: number, seed: number): number {
  let value = Math.imul(x + seed * 17, 374761393) + Math.imul(y + seed * 31, 668265263);
  value = Math.imul(value ^ (value >>> 13), 1274126177);
  return (value ^ (value >>> 16)) >>> 0;
}

function makeGrid(): CellGrid {
  return Array.from({ length: ASCII_ROWS }, () => Array<Cell | null>(ASCII_COLUMNS).fill(null));
}

function put(
  grid: CellGrid,
  column: number,
  row: number,
  glyph: string,
  color: string,
  alpha = 1,
): void {
  if (column < 0 || column >= ASCII_COLUMNS || row < 0 || row >= ASCII_ROWS) return;
  grid[row][column] = { glyph, color, alpha };
}

function worldCell(value: number, camera: number, cellSize: number): number {
  return Math.floor((value - camera) / cellSize);
}

function drawSky(
  grid: CellGrid,
  state: WorldState,
  camera: Point,
  tick: number,
  reducedMotion: boolean,
) {
  const palette = PALETTES[state];
  const scroll = Math.floor((camera.x * (state === 'awake' ? 0.08 : 0.035)) / ASCII_CELL_WIDTH);
  for (let row = 0; row < 15; row++) {
    for (let column = 0; column < ASCII_COLUMNS; column++) {
      const worldColumn = column + scroll;
      const noise = hash(worldColumn, row, state === 'awake' ? 29 : 11);
      if (state === 'awake') {
        if (noise % 13 === 0) {
          const glyph = reducedMotion || tick % 4 === 0 ? '0' : '1';
          put(grid, column, row, glyph, palette.spark, 0.34);
        } else if (noise % 19 === 0) {
          put(grid, column, row, ':', palette.line, 0.48);
        }
      } else if (state === 'dormant' && noise % 31 === 0) {
        put(grid, column, row, noise % 2 ? '.' : '*', palette.spark, 0.5);
      }
    }
  }

  // A distant ASCII skyline, built from character outlines rather than images.
  const skylineOffset = Math.floor((camera.x * 0.16) / ASCII_CELL_WIDTH);
  for (let column = 0; column < ASCII_COLUMNS; column++) {
    const worldColumn = column + skylineOffset;
    const seed = hash(worldColumn, 0, state === 'awake' ? 43 : 23);
    const buildingHeight = 3 + (seed % 7);
    const top = 14 - buildingHeight;
    const width = 3 + (seed % 5);
    const isBuildingEdge = column === 0 || hash(worldColumn - 1, 0, 7) % 5 === 0;
    if (isBuildingEdge) {
      put(grid, column, top, '+', palette.edge, 0.58);
      for (let row = top + 1; row < 15; row++) {
        const glyph = row === 14 ? '=' : row % 3 === 0 ? ':' : '|';
        put(grid, column, row, glyph, palette.far, 0.52);
      }
    }
    if (seed % 3 === 0) {
      for (let offset = 1; offset < width && column + offset < ASCII_COLUMNS; offset++) {
        put(grid, column + offset, top, '-', palette.far, 0.42);
        if (state === 'awake' && seed % 2 === 0 && offset % 2 === 0) {
          put(grid, column + offset, top + 2, '.', palette.window, 0.58);
        }
      }
    }
  }
}

function drawPlatform(
  grid: CellGrid,
  entity: EntitySnapshot,
  camera: Point,
  state: WorldState,
  tick: number,
): void {
  const palette = PALETTES[state];
  const left = worldCell(entity.x, camera.x, ASCII_CELL_WIDTH);
  const right = Math.ceil((entity.x + entity.width - camera.x) / ASCII_CELL_WIDTH);
  const top = worldCell(entity.y, camera.y, ASCII_CELL_HEIGHT);
  const bottom = Math.ceil((entity.y + entity.height - camera.y) / ASCII_CELL_HEIGHT);
  const active = entity.activeIn === 'both' || entity.activeIn === state;
  if (right <= 0 || left >= ASCII_COLUMNS || bottom <= 0 || top >= ASCII_ROWS) return;

  if (entity.type === 'one-way') {
    for (let column = left; column < right; column++) {
      put(grid, column, top, column % 4 === 0 ? '+' : '-', active ? palette.edge : palette.line, 1);
    }
    if (active && bottom - top > 1) {
      for (let column = left + 1; column < right - 1; column += 3) {
        put(grid, column, top + 1, '|', palette.dark, 0.8);
      }
    }
    return;
  }

  if (entity.type === 'spikes') {
    for (let column = left; column < right; column++) {
      put(grid, column, top, '^', active ? '#FF4D8D' : palette.line, 1);
    }
    return;
  }

  const isCorrupted = entity.type === 'corrupted';
  for (let row = top; row < bottom; row++) {
    for (let column = left; column < right; column++) {
      const edge = row === top || column === left || column === right - 1;
      if (!active) {
        if (edge && (column + row) % 2 === 0) put(grid, column, row, ':', palette.line, 0.8);
      } else if (edge) {
        const glyph = row === top ? '=' : '|';
        put(grid, column, row, glyph, isCorrupted ? '#FF4D8D' : palette.edge, 1);
      } else {
        const noise = hash(column, row, isCorrupted ? 91 : state === 'awake' ? 61 : 37);
        const glyph = isCorrupted ? (noise % 3 === 0 ? '!' : '#') : noise % 5 === 0 ? '+' : '#';
        put(grid, column, row, glyph, isCorrupted ? '#FF4D8D' : palette.base, 0.72);
      }
    }
  }

  // Tiny circuit traces make the two world states read differently without
  // introducing any image-based terrain.
  if (active && !isCorrupted && bottom - top > 2 && tick % 90 < 72) {
    const traceColumn = left + 1 + Math.floor((tick + entity.x) % Math.max(1, right - left - 2));
    put(grid, traceColumn, top + 1, state === 'awake' ? '0' : '.', palette.edge, 0.82);
  }
}

function drawEntityGlyph(
  grid: CellGrid,
  entity: EntitySnapshot,
  camera: Point,
  state: WorldState,
  tick: number,
) {
  if (
    entity.type === 'solid' ||
    entity.type === 'one-way' ||
    entity.type === 'spikes' ||
    entity.type === 'corrupted'
  ) {
    drawPlatform(grid, entity, camera, state, tick);
    return;
  }

  const centerColumn = worldCell(entity.x + entity.width / 2, camera.x, ASCII_CELL_WIDTH);
  const centerRow = worldCell(entity.y + entity.height / 2, camera.y, ASCII_CELL_HEIGHT);
  const palette = PALETTES[state];
  switch (entity.type) {
    case 'discovery':
    case 'fragment':
    case 'anomaly':
      if (!entity.collected) {
        put(grid, centerColumn - 1, centerRow, '.', palette.window, 0.72);
        put(grid, centerColumn, centerRow, entity.type === 'anomaly' ? '?' : '*', '#E9E0CC', 1);
        put(grid, centerColumn + 1, centerRow, '.', palette.window, 0.72);
        if (tick % 60 < 45) put(grid, centerColumn, centerRow - 1, '+', palette.edge, 0.7);
      }
      break;
    case 'checkpoint':
      put(grid, centerColumn, centerRow - 1, '|', palette.edge);
      put(grid, centerColumn - 1, centerRow, '-', palette.edge);
      put(grid, centerColumn, centerRow, '+', '#E9E0CC');
      put(grid, centerColumn + 1, centerRow, '-', palette.edge);
      put(grid, centerColumn, centerRow + 1, '|', palette.edge);
      break;
    case 'exit':
      put(grid, centerColumn - 2, centerRow - 1, '/', palette.edge);
      put(grid, centerColumn - 1, centerRow - 1, '-', palette.edge);
      put(grid, centerColumn, centerRow - 1, '-', palette.edge);
      put(grid, centerColumn + 1, centerRow - 1, '\\', palette.edge);
      put(grid, centerColumn - 2, centerRow, '<', palette.edge);
      put(grid, centerColumn, centerRow, 'O', '#E9E0CC');
      put(grid, centerColumn + 2, centerRow, '>', palette.edge);
      put(grid, centerColumn - 2, centerRow + 1, '\\', palette.edge);
      put(grid, centerColumn - 1, centerRow + 1, '-', palette.edge);
      put(grid, centerColumn, centerRow + 1, '-', palette.edge);
      put(grid, centerColumn + 1, centerRow + 1, '/', palette.edge);
      break;
  }
}

function paint(context: CanvasRenderingContext2D, grid: CellGrid): void {
  context.save();
  context.font = '7px monospace';
  context.textAlign = 'left';
  context.textBaseline = 'alphabetic';

  for (let row = 0; row < ASCII_ROWS; row++) {
    let column = 0;
    while (column < ASCII_COLUMNS) {
      const cell = grid[row][column];
      if (!cell) {
        column++;
        continue;
      }
      const start = column;
      const color = cell.color;
      const alpha = cell.alpha;
      let text = cell.glyph;
      column++;
      while (column < ASCII_COLUMNS) {
        const next = grid[row][column];
        if (!next || next.color !== color || next.alpha !== alpha) break;
        text += next.glyph;
        column++;
      }
      context.fillStyle = color;
      context.globalAlpha = alpha;
      context.fillText(text, start * ASCII_CELL_WIDTH, row * ASCII_CELL_HEIGHT + 7);
    }
  }
  context.restore();
}

/** Render the entire environment as text glyphs; only the mascot remains artwork. */
export function drawAsciiWorld(
  context: CanvasRenderingContext2D,
  snapshot: GameSnapshot,
  camera: Point,
  reducedMotion: boolean,
): void {
  const { width, height } = context.canvas;
  const state = snapshot.worldState;
  const [top, bottom] = PALETTES[state].sky;
  const background = context.createLinearGradient(0, 0, 0, height);
  background.addColorStop(0, top);
  background.addColorStop(1, bottom);
  context.fillStyle = background;
  context.fillRect(0, 0, width, height);

  const grid = makeGrid();
  drawSky(grid, state, camera, snapshot.tick, reducedMotion);
  for (const entity of snapshot.entities) {
    drawEntityGlyph(grid, entity, camera, state, snapshot.tick);
  }
  paint(context, grid);
}
