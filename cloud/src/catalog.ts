import { SYSTEM_LIST, type SystemId } from "../../web/src/emulator/systems";

/**
 * Descriptions are the only hand-written part of the catalogue. Typing the map as
 * Record<SystemId, string> makes the build fail when a system is added to the web player
 * without a description here, so the MCP catalogue cannot silently fall behind.
 */
const DESCRIPTIONS: Record<SystemId, string> = {
  chip8: "CHIP-8 virtual machine with a 16-key hexadecimal keypad and a 64x32 monochrome display.",
  atari2600: "Atari 2600 console with a single-button joystick and console switches.",
  gameboy: "Nintendo Game Boy (Game Boy Color ROMs included) with a 160x144 screen.",
  gba: "Nintendo Game Boy Advance with a 240x160 display, ten-button controls and cartridge save support.",
  nds: "Nintendo DS handheld with two 256x192 displays, touchscreen input and dual ARM processors.",
  nes: "Nintendo Entertainment System with a 256x240 picture and 8:7 pixels.",
  mastersystem: "Sega Master System with two action buttons. START is the console's Pause button.",
  megadrive: "Sega Mega Drive / Genesis with a six-button pad.",
  gamegear: "Sega Game Gear handheld with a 160x144 visible screen.",
};

export interface CatalogSystem {
  id: SystemId;
  name: string;
  description: string;
  frame_rate_hz: number;
  extensions: string[];
  actions: string[];
  action_labels: Record<string, string>;
}

/** Supported systems, derived from the web player's own definitions (single source of truth). */
export const CATALOG: readonly CatalogSystem[] = SYSTEM_LIST.map((system) => ({
  id: system.id,
  name: system.label,
  description: DESCRIPTIONS[system.id],
  frame_rate_hz: system.frameRate,
  extensions: [...system.extensions],
  actions: system.actions.map((action) => action.id),
  action_labels: Object.fromEntries(system.actions.map((action) => [action.id, action.label])),
}));
