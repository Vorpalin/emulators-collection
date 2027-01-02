import type { SystemId } from './systems';

type Direction = 'up' | 'down' | 'left' | 'right';

export interface PadMapping {
  directions: Record<Direction, string>;
  buttons: Record<string, number[]>;
}

const FACE_BUTTONS = [0, 1, 2, 3];
const STICK_DEADZONE = 0.5;
const GB_LIKE_DIRECTIONS: Record<Direction, string> = {
  up: 'UP',
  down: 'DOWN',
  left: 'LEFT',
  right: 'RIGHT',
};

export const GAMEPAD_MAPPINGS: Record<SystemId, PadMapping> = {
  gba: {
    directions: GB_LIKE_DIRECTIONS,
    buttons: { A: [1, 3], B: [0, 2], SELECT: [8], START: [9], L: [4], R: [5] },
  },
  gameboy: {
    directions: GB_LIKE_DIRECTIONS,
    buttons: { A: [1, 3], B: [0, 2], SELECT: [8], START: [9] },
  },
  nds: {
    directions: GB_LIKE_DIRECTIONS,
    buttons: { A: [1, 3], B: [0, 2], SELECT: [8], START: [9], L: [4], R: [5] },
  },
  nes: {
    directions: GB_LIKE_DIRECTIONS,
    buttons: { A: [1, 3], B: [0, 2], SELECT: [8], START: [9] },
  },
  mastersystem: {
    directions: GB_LIKE_DIRECTIONS,
    buttons: { A: [1, 3], B: [0, 2], START: [9] },
  },
  megadrive: {
    directions: GB_LIKE_DIRECTIONS,
    buttons: { A: [0], B: [1], C: [2], X: [4], Y: [3], Z: [5], MODE: [8], START: [9] },
  },
  gamegear: {
    directions: GB_LIKE_DIRECTIONS,
    buttons: { A: [1, 3], B: [0, 2], START: [9] },
  },
  atari2600: {
    directions: GB_LIKE_DIRECTIONS,
    buttons: { FIRE: FACE_BUTTONS, SELECT: [8], RESET: [9] },
  },
  chip8: {
    directions: { up: '2', down: '8', left: '4', right: '6' },
    buttons: { '5': FACE_BUTTONS },
  },
};

/** Reads pressed actions without depending on React or browser UI hooks. */
export function readGamepadActions(mapping: PadMapping): Set<string> {
  const pressed = new Set<string>();
  if (typeof navigator === 'undefined' || typeof navigator.getGamepads !== 'function') {
    return pressed;
  }

  for (const pad of navigator.getGamepads()) {
    if (!pad || !pad.connected) continue;
    const down = (index: number) => pad.buttons[index]?.pressed === true;
    const x = pad.axes[0] ?? 0;
    const y = pad.axes[1] ?? 0;

    if (down(12) || y < -STICK_DEADZONE) pressed.add(mapping.directions.up);
    if (down(13) || y > STICK_DEADZONE) pressed.add(mapping.directions.down);
    if (down(14) || x < -STICK_DEADZONE) pressed.add(mapping.directions.left);
    if (down(15) || x > STICK_DEADZONE) pressed.add(mapping.directions.right);

    for (const [actionId, indices] of Object.entries(mapping.buttons)) {
      if (indices.some((index) => down(index))) pressed.add(actionId);
    }
  }

  return pressed;
}
