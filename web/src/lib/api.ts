const NON_JSON_ERROR =
  'The API returned a non-JSON response. /api is probably not routed to the Worker (check the dev proxy or the Pages Function).';

/**
 * Same-origin client for the Cloudflare Pages Function proxy and Worker API.
 * Better Auth cookies are deliberately sent with every request.
 */
export async function apiRequest<T>(path: string, init: RequestInit = {}): Promise<T> {
  const headers = new Headers(init.headers);
  if (init.body && !headers.has('Content-Type')) {
    headers.set('Content-Type', 'application/json');
  }
  const response = await fetch(`/api/${path.replace(/^\/+/, '')}`, {
    ...init,
    credentials: 'include',
    headers,
  });
  const isJson = response.headers.get('Content-Type')?.includes('json') ?? false;

  if (!response.ok) {
    const payload = isJson
      ? ((await response.json().catch(() => null)) as {
          error?: string;
          message?: string;
        } | null)
      : null;
    throw new Error(
      payload?.error ?? payload?.message ?? `API request failed (${response.status})`,
    );
  }

  if (response.status === 204) return undefined as T;
  // A SPA fallback answers unknown paths with index.html and a 200 status.
  if (!isJson) throw new Error(NON_JSON_ERROR);
  return (await response.json()) as T;
}
