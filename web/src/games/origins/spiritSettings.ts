export const SPIRIT_INTENSITIES = ['discreet', 'normal', 'expressive'] as const;
export type SpiritIntensity = (typeof SPIRIT_INTENSITIES)[number];

const GLOBAL_KEY = 'portalbyte-origins-spirit-intensity';

export function isSpiritIntensity(value: unknown): value is SpiritIntensity {
  return typeof value === 'string' && SPIRIT_INTENSITIES.includes(value as SpiritIntensity);
}

export function readGlobalSpiritIntensity(): SpiritIntensity {
  try {
    const value: unknown = JSON.parse(localStorage.getItem(GLOBAL_KEY) ?? 'null');
    return isSpiritIntensity(value) ? value : 'normal';
  } catch {
    return 'normal';
  }
}

export function writeGlobalSpiritIntensity(value: SpiritIntensity): void {
  try {
    localStorage.setItem(GLOBAL_KEY, JSON.stringify(value));
  } catch {
    // Presentation preferences are optional and must never prevent gameplay.
  }
}

export function resolveSpiritIntensity(
  global: SpiritIntensity,
  slot: SpiritIntensity | null,
): SpiritIntensity {
  return slot ?? global;
}
