import type { EntitySnapshot, GameSnapshot, Point } from './types.ts';

// Placeholder shapes until the sprites exist. Colors from docs/games/origins.md.
const WORLDS = {
  dormant: { background: '#07070F', solid: '#2F3F8F', edge: '#8B5CF6' },
  awake: { background: '#12122A', solid: '#2F6BFF', edge: '#3FE0FF' },
};
const HAZARD = '#FF4D8D';
const CREAM = '#E9E0CC';
const AMBER = '#F0A44B';
const HIGHLIGHT = '#F4F7FF';

function interpolate(previous: Point, current: Point, alpha: number): Point {
  return {
    x: previous.x + (current.x - previous.x) * alpha,
    y: previous.y + (current.y - previous.y) * alpha,
  };
}

export function createRenderer(context: CanvasRenderingContext2D) {
  const { width, height } = context.canvas;

  function drawEntity(entity: EntitySnapshot, snapshot: GameSnapshot, x: number, y: number) {
    const colors = WORLDS[snapshot.worldState];
    const active = entity.activeIn === 'both' || entity.activeIn === snapshot.worldState;
    const w = entity.width;
    const h = entity.height;

    if (entity.type === 'discovery') {
      if (entity.collected) return;
      context.fillStyle = AMBER;
      context.fillRect(x + 3, y + 3, w - 6, h - 6);
    } else if (entity.type === 'checkpoint' || entity.type === 'exit') {
      context.strokeStyle = entity.type === 'exit' ? HIGHLIGHT : AMBER;
      context.strokeRect(x + 0.5, y + 0.5, w - 1, h - 1);
    } else if (entity.type === 'spikes' || (entity.type === 'corrupted' && !active)) {
      // A spiked shape, so that danger never relies on color alone.
      if (!active && entity.type === 'spikes') return drawOutline(x, y, w, h, colors.edge);
      context.fillStyle = HAZARD;
      context.beginPath();
      for (let offset = 0; offset < w; offset += 8) {
        context.moveTo(x + offset, y + h);
        context.lineTo(x + offset + 4, y);
        context.lineTo(x + offset + 8, y + h);
      }
      context.fill();
    } else if (!active) {
      drawOutline(x, y, w, h, colors.edge);
    } else {
      context.fillStyle = colors.solid;
      context.fillRect(x, y, w, h);
      context.fillStyle = colors.edge;
      context.fillRect(x, y, w, 2);
    }
  }

  function drawOutline(x: number, y: number, w: number, h: number, color: string) {
    context.strokeStyle = color;
    context.setLineDash([3, 3]);
    context.strokeRect(x + 0.5, y + 0.5, w - 1, h - 1);
    context.setLineDash([]);
  }

  return {
    draw(snapshot: GameSnapshot, alpha: number) {
      const camera = interpolate(snapshot.camera.previous, snapshot.camera.current, alpha);
      const cameraX = Math.round(camera.x);
      const cameraY = Math.round(camera.y);
      context.fillStyle = WORLDS[snapshot.worldState].background;
      context.fillRect(0, 0, width, height);

      for (const entity of snapshot.entities) {
        const x = Math.round(entity.x) - cameraX;
        const y = Math.round(entity.y) - cameraY;
        if (x + entity.width < 0 || x > width || y + entity.height < 0 || y > height) continue;
        drawEntity(entity, snapshot, x, y);
      }

      const { player } = snapshot;
      if (player.animation === 'death') return;
      const position = interpolate(player.previous, player.current, alpha);
      const x = Math.round(position.x) - cameraX;
      const y = Math.round(position.y) - cameraY;
      context.fillStyle = CREAM;
      context.fillRect(x, y, player.width, player.height);
      context.fillStyle = AMBER;
      context.fillRect(x + (player.facing === 'left' ? 1 : player.width - 4), y + 3, 3, 3);
    },
  };
}
