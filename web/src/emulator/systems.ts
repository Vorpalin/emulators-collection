export type SystemId =
  | 'chip8'
  | 'atari2600'
  | 'gameboy'
  | 'gba'
  | 'nds'
  | 'nes'
  | 'mastersystem'
  | 'gamegear'
  | 'megadrive';

/**
 * Defines the structure of an action within a system, including its unique identifier, display label, and associated key code.
 * Each action represents a specific input or control that can be triggered within the emulator session for the corresponding system.
 * @property {string} id - The unique identifier for the action, used to reference it in bindings and input handling.
 * @property {string} label - The display label for the action, used in user interfaces to describe the action.
 * @property {number} key - The key code associated with the action, representing the input that triggers it.
 */
export interface ActionDef {
  /**
   * The unique identifier for the action, used to reference it in bindings and input handling.
   */
  id: string;
  /**
   * The display label for the action, used in user interfaces to describe the action.
   */
  label: string;
  /**
   * The key code associated with the action, representing the input that triggers it.
   */
  key: number;
}

/**
 * Defines the structure of a system within the emulator, including its unique identifier, display label, supported file extensions, display aspect ratio, available actions, and default input bindings.
 * Each system represents a specific platform or console that can be emulated, with its own set of actions and input configurations.
 * @property {SystemId} id - The unique identifier for the system, used to reference it in the emulator session.
 * @property {string} label - The display label for the system, used in user interfaces to describe the system.
 * @property {string[]} extensions - The list of supported file extensions for ROMs associated with the system.
 * @property {number} displayAspect - The aspect ratio of the display for the system, used to correctly render the output.
 * @property {ActionDef[]} actions - The list of available actions for the system, defining the inputs that can be triggered.
 * @property {Record<string, string>} defaultBindings - The default input bindings for the system, mapping action identifiers to key codes or input sources.
 */
export interface SystemDef {
  /**
   * The unique identifier for the system, used to reference it in the emulator session.
   */
  id: SystemId;
  /**
   * The display label for the system, used in user interfaces to describe the system.
   */
  label: string;
  /**
   * The list of supported file extensions for ROMs associated with the system.
   */
  extensions: string[];
  /**
   * The aspect ratio of the display for the system, used to correctly render the output.
   */
  displayAspect: number;
  /** Number of native video displays exposed by this system (defaults to one). */
  displayCount?: number;
  /**
   * Nominal frame rate (Hz), used when audio cannot pace emulation.
   */
  frameRate: number;
  /** Optional aspect-ratio overrides offered by the display settings panel. */
  aspectRatios?: { value: string; aspect: number; label: string }[];
  /** Optional color palettes offered by the display settings panel. */
  palettes?: { value: string; label: string }[];
  /**
   * The list of available actions for the system, defining the inputs that can be triggered.
   */
  actions: ActionDef[];
  /**
   * The default input bindings for the system, mapping action identifiers to key codes or input sources.
   */
  defaultBindings: Record<string, string | string[]>;
}

const HEX = '0123456789ABCDEF'.split('');
const CHIP8_DIRECTION_BINDINGS: Record<string, string[]> = {
  '2': ['Digit2', 'ArrowUp', 'KeyW'],
  '8': ['Digit8', 'ArrowDown', 'KeyS'],
  '4': ['Digit4', 'ArrowLeft', 'KeyA'],
  '6': ['Digit6', 'ArrowRight', 'KeyD'],
};

export const SYSTEMS: Record<SystemId, SystemDef> = {
  chip8: {
    id: 'chip8',
    label: 'CHIP-8',
    extensions: ['.ch8'],
    displayAspect: 2,
    frameRate: 60,
    actions: HEX.map((h) => ({ id: h, label: h, key: parseInt(h, 16) })),
    defaultBindings: Object.fromEntries(
      HEX.map((h) => [h, CHIP8_DIRECTION_BINDINGS[h] ?? (/\d/.test(h) ? `Digit${h}` : `Key${h}`)]),
    ),
  },
  atari2600: {
    id: 'atari2600',
    label: 'Atari 2600',
    extensions: ['.a26', '.bin'],
    displayAspect: 320 / 312,
    frameRate: 59.92,
    actions: [
      { id: 'RIGHT', label: 'Right', key: 0 },
      { id: 'LEFT', label: 'Left', key: 1 },
      { id: 'DOWN', label: 'Down', key: 2 },
      { id: 'UP', label: 'Up', key: 3 },
      { id: 'FIRE', label: 'Fire', key: 4 },
      { id: 'RESET', label: 'Reset', key: 5 },
      { id: 'SELECT', label: 'Select', key: 6 },
    ],
    defaultBindings: {
      RIGHT: ['ArrowRight', 'KeyD'],
      LEFT: ['ArrowLeft', 'KeyA'],
      DOWN: ['ArrowDown', 'KeyS'],
      UP: ['ArrowUp', 'KeyW'],
      FIRE: 'Space',
      RESET: 'Enter',
      SELECT: 'ShiftRight',
    },
  },
  gameboy: {
    id: 'gameboy',
    label: 'Game Boy',
    extensions: ['.gb', '.gbc'],
    displayAspect: 160 / 144,
    frameRate: 59.7275,
    palettes: [
      { value: 'gb-green', label: 'classicGreen' },
      { value: 'gb-gray', label: 'grayscale' },
      { value: 'gb-blue', label: 'bluePalette' },
    ],
    actions: [
      { id: 'RIGHT', label: 'Right', key: 0 },
      { id: 'LEFT', label: 'Left', key: 1 },
      { id: 'UP', label: 'Up', key: 2 },
      { id: 'DOWN', label: 'Down', key: 3 },
      { id: 'A', label: 'A', key: 4 },
      { id: 'B', label: 'B', key: 5 },
      { id: 'SELECT', label: 'Select', key: 6 },
      { id: 'START', label: 'Start', key: 7 },
    ],
    defaultBindings: {
      RIGHT: ['ArrowRight', 'KeyD'],
      LEFT: ['ArrowLeft', 'KeyA'],
      UP: ['ArrowUp', 'KeyW'],
      DOWN: ['ArrowDown', 'KeyS'],
      A: 'KeyK',
      B: 'KeyL',
      SELECT: 'ShiftRight',
      START: 'Enter',
    },
  },
  gba: {
    id: 'gba',
    label: 'Game Boy Advance',
    extensions: ['.gba', '.agb'],
    displayAspect: 3 / 2,
    frameRate: 59.7275,
    actions: [
      { id: 'A', label: 'A', key: 0 },
      { id: 'B', label: 'B', key: 1 },
      { id: 'SELECT', label: 'Select', key: 2 },
      { id: 'START', label: 'Start', key: 3 },
      { id: 'RIGHT', label: 'Right', key: 4 },
      { id: 'LEFT', label: 'Left', key: 5 },
      { id: 'UP', label: 'Up', key: 6 },
      { id: 'DOWN', label: 'Down', key: 7 },
      { id: 'R', label: 'R', key: 8 },
      { id: 'L', label: 'L', key: 9 },
    ],
    defaultBindings: {
      A: 'KeyK',
      B: 'KeyL',
      SELECT: 'ShiftRight',
      START: 'Enter',
      RIGHT: ['ArrowRight', 'KeyD'],
      LEFT: ['ArrowLeft', 'KeyA'],
      UP: ['ArrowUp', 'KeyW'],
      DOWN: ['ArrowDown', 'KeyS'],
      R: 'KeyI',
      L: 'KeyU',
    },
  },
  nds: {
    id: 'nds',
    label: 'Nintendo DS',
    extensions: ['.nds'],
    displayAspect: 4 / 3,
    displayCount: 2,
    frameRate: 59.8261,
    actions: [
      { id: 'A', label: 'A', key: 0 },
      { id: 'B', label: 'B', key: 1 },
      { id: 'SELECT', label: 'Select', key: 2 },
      { id: 'START', label: 'Start', key: 3 },
      { id: 'RIGHT', label: 'Right', key: 4 },
      { id: 'LEFT', label: 'Left', key: 5 },
      { id: 'UP', label: 'Up', key: 6 },
      { id: 'DOWN', label: 'Down', key: 7 },
      { id: 'R', label: 'R', key: 8 },
      { id: 'L', label: 'L', key: 9 },
    ],
    defaultBindings: {
      A: 'KeyK',
      B: 'KeyL',
      SELECT: 'ShiftRight',
      START: 'Enter',
      RIGHT: ['ArrowRight', 'KeyD'],
      LEFT: ['ArrowLeft', 'KeyA'],
      UP: ['ArrowUp', 'KeyW'],
      DOWN: ['ArrowDown', 'KeyS'],
      R: 'KeyI',
      L: 'KeyU',
    },
  },
  nes: {
    id: 'nes',
    label: 'NES',
    extensions: ['.nes'],
    // 256x240 pixels shown with the 8:7 pixel aspect ratio of the NES.
    displayAspect: (256 / 240) * (8 / 7),
    frameRate: 60.0988,
    aspectRatios: [
      { value: '8:7', aspect: 8 / 7, label: 'nesRatio' },
      { value: '4:3', aspect: 4 / 3, label: 'fourThreeRatio' },
    ],
    actions: [
      { id: 'RIGHT', label: 'Right', key: 0 },
      { id: 'LEFT', label: 'Left', key: 1 },
      { id: 'UP', label: 'Up', key: 2 },
      { id: 'DOWN', label: 'Down', key: 3 },
      { id: 'A', label: 'A', key: 4 },
      { id: 'B', label: 'B', key: 5 },
      { id: 'SELECT', label: 'Select', key: 6 },
      { id: 'START', label: 'Start', key: 7 },
    ],
    defaultBindings: {
      RIGHT: ['ArrowRight', 'KeyD'],
      LEFT: ['ArrowLeft', 'KeyA'],
      UP: ['ArrowUp', 'KeyW'],
      DOWN: ['ArrowDown', 'KeyS'],
      A: 'KeyK',
      B: 'KeyL',
      SELECT: 'ShiftRight',
      START: 'Enter',
    },
  },
  mastersystem: {
    id: 'mastersystem',
    label: 'Master System',
    extensions: ['.sms'],
    // 256x192 pixels, displayed at 4:3.
    displayAspect: 4 / 3,
    frameRate: 59.92,
    actions: [
      { id: 'RIGHT', label: 'Right', key: 0 },
      { id: 'LEFT', label: 'Left', key: 1 },
      { id: 'UP', label: 'Up', key: 2 },
      { id: 'DOWN', label: 'Down', key: 3 },
      { id: 'A', label: 'Button 1', key: 4 },
      { id: 'B', label: 'Button 2', key: 5 },
      // The console has no Start button: Pause raises a non-maskable interrupt.
      { id: 'START', label: 'Pause', key: 7 },
    ],
    defaultBindings: {
      RIGHT: ['ArrowRight', 'KeyD'],
      LEFT: ['ArrowLeft', 'KeyA'],
      UP: ['ArrowUp', 'KeyW'],
      DOWN: ['ArrowDown', 'KeyS'],
      A: 'KeyK',
      B: 'KeyL',
      START: 'Enter',
    },
  },
  megadrive: {
    id: 'megadrive',
    label: 'Sega Mega Drive',
    extensions: ['.md', '.gen', '.bin', '.smd'],
    // The Mega Drive's active display is 4:3 in both 256- and 320-pixel modes.
    displayAspect: 4 / 3,
    frameRate: 59.92,
    actions: [
      { id: 'RIGHT', label: 'Right', key: 0 },
      { id: 'LEFT', label: 'Left', key: 1 },
      { id: 'UP', label: 'Up', key: 2 },
      { id: 'DOWN', label: 'Down', key: 3 },
      { id: 'A', label: 'A', key: 4 },
      { id: 'B', label: 'B', key: 5 },
      { id: 'C', label: 'C', key: 6 },
      { id: 'START', label: 'Start', key: 7 },
      { id: 'X', label: 'X', key: 8 },
      { id: 'Y', label: 'Y', key: 9 },
      { id: 'Z', label: 'Z', key: 10 },
      { id: 'MODE', label: 'Mode', key: 11 },
    ],
    defaultBindings: {
      RIGHT: ['ArrowRight', 'KeyD'],
      LEFT: ['ArrowLeft', 'KeyA'],
      UP: ['ArrowUp', 'KeyW'],
      DOWN: ['ArrowDown', 'KeyS'],
      A: 'KeyK',
      B: 'KeyL',
      C: 'KeyJ',
      START: 'Enter',
      X: 'KeyU',
      Y: 'KeyI',
      Z: 'KeyO',
      MODE: 'ShiftRight',
    },
  },
  gamegear: {
    id: 'gamegear',
    label: 'Game Gear',
    extensions: ['.gg'],
    // 160x144 pixels (10:9).
    displayAspect: 160 / 144,
    frameRate: 59.92,
    actions: [
      { id: 'RIGHT', label: 'Right', key: 0 },
      { id: 'LEFT', label: 'Left', key: 1 },
      { id: 'UP', label: 'Up', key: 2 },
      { id: 'DOWN', label: 'Down', key: 3 },
      { id: 'A', label: 'Button 1', key: 4 },
      { id: 'B', label: 'Button 2', key: 5 },
      { id: 'START', label: 'Start', key: 7 },
    ],
    defaultBindings: {
      RIGHT: ['ArrowRight', 'KeyD'],
      LEFT: ['ArrowLeft', 'KeyA'],
      UP: ['ArrowUp', 'KeyW'],
      DOWN: ['ArrowDown', 'KeyS'],
      A: 'KeyK',
      B: 'KeyL',
      START: 'Enter',
    },
  },
};

export const SYSTEM_LIST: SystemDef[] = Object.values(SYSTEMS);

/**
 * Detects the system type based on the provided filename by checking its extension against the known extensions for each system.
 * If a matching system is found, its SystemId is returned; otherwise, null is returned.
 * @param filename - The name of the file (including its extension) to be checked against the known system extensions.
 * @returns The SystemId of the detected system if a match is found; otherwise, null.
 */
export function detectSystem(filename: string): SystemId | null {
  const lower = filename.toLowerCase();
  const matches = SYSTEM_LIST.filter((system) =>
    system.extensions.some((extension) => lower.endsWith(extension)),
  );

  // Ambiguous extensions (notably .bin) must be selected by the user.
  return matches.length === 1 ? matches[0].id : null;
}

export const ACCEPTED_EXTENSIONS = SYSTEM_LIST.flatMap((s) => s.extensions).join(',');
