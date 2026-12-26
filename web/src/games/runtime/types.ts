/** Lifecycle of the runtime. `idle` means that no game has been launched. */
export type GameStatus = 'idle' | 'loading' | 'ready' | 'running' | 'paused' | 'stopping' | 'error';

export interface LaunchOptions {
  saveSlot: number;
  signal?: AbortSignal;
}

export interface GameSession {
  initialize(signal: AbortSignal): Promise<void>;
  /** Runs exactly one fixed simulation tick. */
  update(): void;
  /** `alpha` is the interpolation factor in [0, 1). */
  render(alpha: number): void;
  pause(): void;
  resume(): void;
  save(): Promise<void>;
  destroy(): Promise<void>;
}

export interface GameRuntime {
  launch(gameId: string, options: LaunchOptions): Promise<GameSession>;
  pause(): void;
  resume(): void;
  stop(): Promise<void>;
  getStatus(): GameStatus;
}
