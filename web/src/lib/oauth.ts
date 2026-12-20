/**
 * Extract only Better Auth's signed OAuth continuation parameters from a page URL.
 * The authorization server verifies this value again when consent or sign-in is submitted.
 */
export function getSignedOAuthQuery(search: string): string | undefined {
  const params = new URLSearchParams(search);
  const signedKeys = new Set(["sig", "ba_param", ...params.getAll("ba_param")]);
  const signed = new URLSearchParams(
    [...params.entries()].filter(([key]) => signedKeys.has(key)),
  );
  const value = signed.toString();
  return value || undefined;
}
