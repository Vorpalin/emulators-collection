/** Pure validation for values read from the save-state store. */
export interface SaveStatePayload {
  gameId: string;
  slotId: string;
  name: string;
  data: string;
  thumbnail?: string;
  createdAt: number;
  updatedAt: number;
}

export function validateSaveStatePayload(value: unknown): value is SaveStatePayload {
  if (!value || typeof value !== 'object') return false;
  const record = value as Record<string, unknown>;
  return (
    typeof record.gameId === 'string' &&
    record.gameId.trim().length > 0 &&
    typeof record.slotId === 'string' &&
    record.slotId.trim().length > 0 &&
    typeof record.name === 'string' &&
    record.name.trim().length > 0 &&
    typeof record.data === 'string' &&
    record.data.length > 0 &&
    // Only inline images: a restored backup must not be able to load remote URLs.
    (record.thumbnail === undefined ||
      (typeof record.thumbnail === 'string' && record.thumbnail.startsWith('data:image/'))) &&
    typeof record.createdAt === 'number' &&
    Number.isFinite(record.createdAt) &&
    typeof record.updatedAt === 'number' &&
    Number.isFinite(record.updatedAt)
  );
}
