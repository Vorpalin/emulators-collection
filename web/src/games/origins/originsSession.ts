import type { GameSession } from '../runtime/types.ts';
import type { InputSource } from './input.ts';
import type { OriginsEngine } from './originsEngine.ts';
import type { GameEvent, GameSnapshot } from './types.ts';

export interface SaveSlot {
  read(): Promise<string | null>;
  write(state: string): Promise<void>;
  readSpiritIntensity?(): Promise<'discreet' | 'normal' | 'expressive' | null>;
  writeSpiritIntensity?(value: 'discreet' | 'normal' | 'expressive' | null): Promise<void>;
}

export interface OriginsSessionDependencies {
  engine: OriginsEngine;
  input: InputSource;
  renderer: { draw(snapshot: GameSnapshot, alpha: number): void; ready?: Promise<unknown> };
  save: SaveSlot;
  levelJson: string;
  onEvent(event: GameEvent): void;
  onError(error: unknown): void;
}

const AUTOSAVE_EVENTS = new Set(['checkpoint-reached', 'discovery-found', 'level-completed']);

export function createOriginsSession(dependencies: OriginsSessionDependencies): GameSession {
  const { engine, input, renderer, save, levelJson, onEvent, onError } = dependencies;
  // Writes are chained so that an older state never replaces a newer one.
  let writing = Promise.resolve();

  function write(): Promise<void> {
    const state = engine.saveState();
    writing = writing.catch(() => {}).then(() => save.write(state));
    return writing;
  }

  function dispatchEvents(): void {
    const events = engine.drainEvents();
    events.forEach(onEvent);
    if (events.some((event) => AUTOSAVE_EVENTS.has(event.type))) write().catch(onError);
  }

  return {
    async initialize(signal) {
      await engine.initialize(levelJson, signal);
      await renderer.ready;
      signal.throwIfAborted();
      const state = await save.read();
      signal.throwIfAborted();
      // A save that cannot be loaded is left untouched until the next autosave.
      if (state !== null && !engine.loadState(state)) {
        onError(new Error('The save is incompatible; starting a new game.'));
      }
    },
    update: () => engine.update(input.read()),
    render(alpha) {
      dispatchEvents();
      renderer.draw(engine.getSnapshot(), alpha);
    },
    pause: dispatchEvents,
    resume: () => {
      input.read();
    },
    save: write,
    async destroy() {
      input.dispose();
      engine.destroy();
    },
  };
}
