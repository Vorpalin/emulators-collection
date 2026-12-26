import type { GameInput } from './types.ts';

export type Action = keyof GameInput;

/** Physical keys, so that the bindings work on AZERTY and QWERTY. */
const KEYS: Record<string, Action> = {
  KeyA: 'left',
  ArrowLeft: 'left',
  KeyD: 'right',
  ArrowRight: 'right',
  Space: 'jump',
  KeyE: 'switchWorld',
  KeyR: 'restart',
};
const STICK_THRESHOLD = 0.35;

export interface PadState {
  buttons: readonly { pressed: boolean }[];
  axes: readonly number[];
}

/** Standard gamepad mapping. */
export function readGamepad(pad: PadState | null): GameInput {
  const pressed = (index: number) => pad?.buttons[index]?.pressed ?? false;
  const stick = pad?.axes[0] ?? 0;
  return {
    left: pressed(14) || stick < -STICK_THRESHOLD,
    right: pressed(15) || stick > STICK_THRESHOLD,
    jump: pressed(0),
    switchWorld: pressed(2),
    restart: pressed(3),
  };
}

export interface InputSource {
  read(): GameInput;
  dispose(): void;
}

export function createInput(
  target: EventTarget,
  gamepad: () => PadState | null = () => null,
): InputSource {
  const held = new Set<string>();
  // Keys tapped between two ticks must not be lost.
  const tapped = new Set<string>();
  const listeners = new AbortController();
  const options = { signal: listeners.signal };

  target.addEventListener(
    'keydown',
    (event) => {
      const { code, repeat } = event as KeyboardEvent;
      if (!(code in KEYS)) return;
      event.preventDefault();
      held.add(code);
      if (!repeat) tapped.add(code);
    },
    options,
  );
  target.addEventListener('keyup', (event) => held.delete((event as KeyboardEvent).code), options);
  target.addEventListener('blur', () => held.clear(), options);

  return {
    read() {
      const input = readGamepad(gamepad());
      for (const code of [...held, ...tapped]) input[KEYS[code]] = true;
      tapped.clear();
      return input;
    },
    dispose: () => listeners.abort(),
  };
}
