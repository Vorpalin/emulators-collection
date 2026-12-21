/**
 * Extract only Better Auth's signed OAuth continuation parameters from a page URL.
 * The authorization server verifies this value again when consent or sign-in is submitted.
 */
export function getSignedOAuthQuery(search: string): string | undefined {
  const params = new URLSearchParams(search);
  const signedKeys = new Set(['sig', 'ba_param', ...params.getAll('ba_param')]);
  const signed = new URLSearchParams([...params.entries()].filter(([key]) => signedKeys.has(key)));
  const value = signed.toString();
  return value || undefined;
}

/**
 * Host of the redirect target named in an authorization request, for display on the consent
 * page. Purely informational: the server only redirects to URIs registered for the client.
 */
export function getRedirectHost(search: string): string | undefined {
  const value = new URLSearchParams(search).get('redirect_uri');
  if (!value) return undefined;
  try {
    const url = new URL(value);
    return url.protocol === 'http:' || url.protocol === 'https:' ? url.host : undefined;
  } catch {
    return undefined;
  }
}

export interface PublicOAuthClient {
  client_name?: string;
  client_uri?: string;
}

/** Client-declared metadata is untrusted text: trim and bound it before showing it. */
export function displayClientName(
  client: PublicOAuthClient | null | undefined,
): string | undefined {
  const name = client?.client_name?.replace(/\s+/g, ' ').trim();
  return name ? name.slice(0, 80) : undefined;
}
