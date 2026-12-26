import { GameError } from './gameError.ts';
import type { GameRuntime, GameSession, GameStatus, LaunchOptions } from './types.ts';

export const FIXED_STEP_MS = 1000 / 60;
/** Longest frame that is simulated, to avoid a burst of ticks after a stall. */
export const MAX_FRAME_MS = 250;

export interface GameRuntimeDependencies {
  createSession(gameId: string, options: LaunchOptions, signal: AbortSignal): Promise<GameSession>;
  requestFrame(callback: (timeMs: number) => void): number;
  cancelFrame(handle: number): void;
  /** Reports failures that have no caller to reject. */
  onError(error: GameError): void;
}

export function createGameRuntime(dependencies: GameRuntimeDependencies): GameRuntime {
  const { createSession, requestFrame, cancelFrame, onError } = dependencies;

  let status: GameStatus = 'idle';
  let session: GameSession | null = null;
  let launchController: AbortController | null = null;
  let teardown: Promise<void> = Promise.resolve();
  let pauseRequested = false;
  let frame: number | null = null;
  let lastTime: number | null = null;
  let accumulator = 0;

  function stopLoop(): void {
    if (frame !== null) cancelFrame(frame);
    frame = null;
    lastTime = null;
    accumulator = 0;
  }

  function startLoop(): void {
    stopLoop();
    frame = requestFrame(tick);
  }

  function tick(timeMs: number): void {
    const active = session;
    if (!active || status !== 'running') return;
    accumulator += lastTime === null ? 0 : Math.min(timeMs - lastTime, MAX_FRAME_MS);
    lastTime = timeMs;
    try {
      // The session may pause or stop the runtime from inside update().
      while (accumulator >= FIXED_STEP_MS && session === active && status === 'running') {
        active.update();
        accumulator -= FIXED_STEP_MS;
      }
      if (session !== active || status !== 'running') return;
      active.render(accumulator / FIXED_STEP_MS);
    } catch (error) {
      fail(error);
      return;
    }
    frame = requestFrame(tick);
  }

  /** Destroys a broken session without saving, so a valid save is never overwritten. */
  function fail(cause: unknown): void {
    const broken = session;
    session = null;
    stopLoop();
    status = 'error';
    if (broken) teardown = teardown.then(() => destroy(broken));
    onError(new GameError('session-failed', 'The game session stopped unexpectedly.', cause));
  }

  async function destroy(target: GameSession): Promise<void> {
    try {
      await target.destroy();
    } catch (error) {
      onError(new GameError('destroy-failed', 'The game could not be released.', error));
    }
  }

  /** Saves and destroys the current session, after any release already in progress. */
  function release(): Promise<void> {
    const previous = session;
    session = null;
    stopLoop();
    if (previous) {
      teardown = teardown.then(async () => {
        try {
          await previous.save();
        } catch (error) {
          onError(new GameError('save-failed', 'The game could not be saved.', error));
        }
        await destroy(previous);
      });
    }
    return teardown;
  }

  async function launch(gameId: string, options: LaunchOptions): Promise<GameSession> {
    launchController?.abort();
    const controller = new AbortController();
    launchController = controller;
    const { signal } = controller;
    const abort = () => controller.abort();
    if (options.signal?.aborted) abort();
    options.signal?.addEventListener('abort', abort, { once: true });

    status = 'loading';
    pauseRequested = false;
    let created: GameSession | null = null;
    try {
      await release();
      signal.throwIfAborted();
      created = await createSession(gameId, options, signal);
      signal.throwIfAborted();
      await created.initialize(signal);
      signal.throwIfAborted();

      session = created;
      status = 'ready';
      if (pauseRequested) {
        created.pause();
        status = 'paused';
      } else {
        status = 'running';
        startLoop();
      }
      return created;
    } catch (error) {
      if (session === created) session = null;
      if (created) await destroy(created);
      // A newer launch owns the status once this one has been superseded.
      const current = launchController === controller;
      if (signal.aborted) {
        if (current) status = 'idle';
        throw new GameError('launch-aborted', 'The game launch was cancelled.', error);
      }
      if (current) status = 'error';
      throw new GameError('initialization-failed', 'The game could not start.', error);
    } finally {
      options.signal?.removeEventListener('abort', abort);
    }
  }

  return {
    launch,
    pause() {
      if (status === 'loading') pauseRequested = true;
      if (status !== 'running' || !session) return;
      status = 'paused';
      stopLoop();
      session.pause();
    },
    resume() {
      if (status === 'loading') pauseRequested = false;
      if (status !== 'paused' || !session) return;
      status = 'running';
      session.resume();
      startLoop();
    },
    async stop() {
      launchController?.abort();
      launchController = null;
      status = 'stopping';
      await release();
      // A launch may have started while the session was being released.
      if (launchController === null) status = 'idle';
    },
    getStatus: () => status,
  };
}
