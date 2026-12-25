import { GameError } from '../runtime/gameError.ts';
import type { GameEvent, GameInput, GameSnapshot } from './types.ts';

/** The class exported by the Embind module (src/games/origins/bindings.cc). */
export interface OriginsBinding {
  initialize(levelJson: string): boolean;
  update(
    left: boolean,
    right: boolean,
    jump: boolean,
    switchWorld: boolean,
    restart: boolean,
  ): void;
  getSnapshot(): string;
  drainEvents(): string;
  saveState(): string;
  loadState(state: string): boolean;
  delete(): void;
}

export interface OriginsModule {
  OriginsEngine: new () => OriginsBinding;
}

export interface OriginsEngine {
  initialize(levelJson: string, signal: AbortSignal): Promise<void>;
  update(input: GameInput): void;
  getSnapshot(): GameSnapshot;
  drainEvents(): GameEvent[];
  saveState(): string;
  loadState(state: string): boolean;
  destroy(): void;
}

/** `loadModule` must return a new WASM instance, so that games stay isolated. */
export async function createOriginsEngine(
  loadModule: () => Promise<OriginsModule>,
  signal: AbortSignal,
): Promise<OriginsEngine> {
  signal.throwIfAborted();
  const module = await loadModule();
  signal.throwIfAborted();
  let binding: OriginsBinding | null = new module.OriginsEngine();

  function alive(): OriginsBinding {
    if (!binding) throw new GameError('session-failed', 'The engine has been destroyed.');
    return binding;
  }

  return {
    async initialize(levelJson, initializeSignal) {
      initializeSignal.throwIfAborted();
      if (!alive().initialize(levelJson)) {
        throw new GameError('initialization-failed', 'The level data is invalid.');
      }
    },
    update({ left, right, jump, switchWorld, restart }) {
      alive().update(left, right, jump, switchWorld, restart);
    },
    getSnapshot: () => JSON.parse(alive().getSnapshot()) as GameSnapshot,
    drainEvents: () => JSON.parse(alive().drainEvents()) as GameEvent[],
    saveState: () => alive().saveState(),
    loadState: (state) => alive().loadState(state),
    destroy() {
      binding?.delete();
      binding = null;
    },
  };
}
