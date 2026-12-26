export type GameErrorCode =
  'launch-aborted' | 'initialization-failed' | 'session-failed' | 'save-failed' | 'destroy-failed';

/** Structured error with a stable code. It never carries save contents. */
export class GameError extends Error {
  readonly code: GameErrorCode;

  constructor(code: GameErrorCode, message: string, cause?: unknown) {
    super(message, { cause });
    this.name = 'GameError';
    this.code = code;
  }
}
