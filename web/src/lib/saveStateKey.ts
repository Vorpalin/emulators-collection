/** Compound IndexedDB key: save-state slots are scoped to a single game. */
export function saveStateKey(gameId: string, slotId: string): [string, string] {
  return [gameId, slotId];
}
