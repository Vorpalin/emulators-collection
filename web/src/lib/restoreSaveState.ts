/** Minimal session contract needed to restore a serialized save state. */
export interface SaveStateSession {
  readonly isPaused: boolean;
  pause(): void;
  resume(): void;
  loadState(data: string): boolean;
}

/**
 * Loads a save state without changing the session's original pause state.
 * If loading fails or throws, a session that was running is resumed as well.
 */
export function restoreSaveState(session: SaveStateSession, data: string): boolean {
  const wasPaused = session.isPaused;
  if (!wasPaused) session.pause();

  try {
    return session.loadState(data);
  } finally {
    if (!wasPaused && session.isPaused) session.resume();
  }
}
