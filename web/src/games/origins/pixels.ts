/** A small pixel grid, so that sprites are drawn without antialiasing and can be tested. */
export interface Grid {
  width: number;
  height: number;
  pixels: (string | null)[];
}

export function createGrid(width: number, height: number): Grid {
  return { width, height, pixels: new Array<string | null>(width * height).fill(null) };
}

export function set(grid: Grid, x: number, y: number, color: string | null): void {
  if (x >= 0 && x < grid.width && y >= 0 && y < grid.height) {
    grid.pixels[y * grid.width + x] = color;
  }
}

export function rect(grid: Grid, x: number, y: number, w: number, h: number, color: string): void {
  for (let row = y; row < y + h; row++) {
    for (let column = x; column < x + w; column++) set(grid, column, row, color);
  }
}

/** Fills the pixels whose position satisfies `inside`, tested at their center. */
export function fill(grid: Grid, color: string, inside: (x: number, y: number) => boolean): void {
  for (let y = 0; y < grid.height; y++) {
    for (let x = 0; x < grid.width; x++) {
      if (inside(x + 0.5, y + 0.5)) set(grid, x, y, color);
    }
  }
}

export function ellipse(grid: Grid, cx: number, cy: number, rx: number, ry: number, color: string) {
  fill(grid, color, (x, y) => ((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2 <= 1);
}

/** Deterministic noise in [0, 1), so that the art is the same on every launch. */
export function random(seed: number): () => number {
  let state = seed >>> 0 || 1;
  return () => {
    state = (Math.imul(state, 48271) >>> 0) % 2147483647;
    return state / 2147483647;
  };
}
