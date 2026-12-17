import { LocalizedError } from './errors.ts';

/** Convert unknown thrown values into a safe, readable message for the UI. */
export function toErrorMessage(
  error: unknown,
  fallback = 'Something went wrong. Please try again.',
): string {
  if (error instanceof LocalizedError) return error.message;
  if (error instanceof Error && error.message.trim()) return error.message;
  if (typeof error === 'string' && error.trim()) return error.trim();
  return fallback;
}
