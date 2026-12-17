/** Normalize user-provided library titles before persisting metadata. */
export function normalizeGameTitle(value: string): string {
  const title = value.replace(/[\u0000-\u001f\u007f]/g, '').trim();
  if (!title) throw new Error('A game title cannot be empty.');
  if (title.length > 80) throw new Error('A game title cannot exceed 80 characters.');
  return title;
}
