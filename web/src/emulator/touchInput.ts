/**
 * Apply one touch-control transition without mutating the current set.
 * Returns null for duplicate press/release events so callers can avoid
 * emitting duplicate emulator input events.
 */
export function transitionPressedActions(
  current: ReadonlySet<string>,
  actionId: string,
  pressed: boolean,
): Set<string> | null {
  if (current.has(actionId) === pressed) return null;

  const next = new Set(current);
  if (pressed) next.add(actionId);
  else next.delete(actionId);
  return next;
}
