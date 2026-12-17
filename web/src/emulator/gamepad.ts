import { useEffect, useState } from 'react';

export { GAMEPAD_MAPPINGS, readGamepadActions } from './gamepadMapping';
export type { PadMapping } from './gamepadMapping';

/** Returns the first connected controller name, or null when none is connected. */
export function useGamepadName(): string | null {
  const [name, setName] = useState<string | null>(null);

  useEffect(() => {
    const refresh = () => {
      const pads =
        typeof navigator !== 'undefined' && typeof navigator.getGamepads === 'function'
          ? navigator.getGamepads()
          : [];
      const pad = Array.from(pads).find((candidate) => candidate?.connected);
      setName(pad ? pad.id : null);
    };

    refresh();
    window.addEventListener('gamepadconnected', refresh);
    window.addEventListener('gamepaddisconnected', refresh);
    return () => {
      window.removeEventListener('gamepadconnected', refresh);
      window.removeEventListener('gamepaddisconnected', refresh);
    };
  }, []);

  return name;
}
