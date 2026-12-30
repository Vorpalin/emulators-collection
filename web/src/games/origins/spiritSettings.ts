export const SPIRIT_INTENSITIES = ['discreet', 'normal', 'expressive'] as const;
export type SpiritIntensity = (typeof SPIRIT_INTENSITIES)[number];

const GLOBAL_KEY = 'portalbyte-origins-spirit-intensity';
const SLOT_KEY = (slot: number) => `portalbyte-origins-spirit-intensity-slot-${slot}`;

export function isSpiritIntensity(value: unknown): value is SpiritIntensity {
  return typeof value === 'string' && SPIRIT_INTENSITIES.includes(value as SpiritIntensity);
}

function read(key: string): SpiritIntensity | null {
  try {
    const value: unknown = JSON.parse(localStorage.getItem(key) ?? 'null');
    return isSpiritIntensity(value) ? value : null;
  } catch {
    return null;
  }
}

function write(key: string, value: SpiritIntensity | null): void {
  try {
    if (value === null) localStorage.removeItem(key);
    else localStorage.setItem(key, JSON.stringify(value));
  } catch {
    // Presentation preferences are optional and must never prevent gameplay.
  }
}

export function readGlobalSpiritIntensity(): SpiritIntensity {
  return read(GLOBAL_KEY) ?? 'normal';
}

export function writeGlobalSpiritIntensity(value: SpiritIntensity): void {
  write(GLOBAL_KEY, value);
}

export function readSlotSpiritIntensity(slot: number): SpiritIntensity | null {
  return read(SLOT_KEY(slot));
}

export function writeSlotSpiritIntensity(slot: number, value: SpiritIntensity | null): void {
  write(SLOT_KEY(slot), value);
}

export function resolveSpiritIntensity(
  global: SpiritIntensity,
  slot: SpiritIntensity | null,
): SpiritIntensity {
  return slot ?? global;
}
