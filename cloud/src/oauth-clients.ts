import { APIError, createAuthMiddleware } from "better-auth/api";

/**
 * Redirect URIs that dynamically registered MCP clients may use.
 *
 * Open (unauthenticated) dynamic client registration is an interoperability fallback, so
 * we only accept redirect targets of known hosted MCP clients plus loopback URIs used by
 * native clients (RFC 8252): Claude Code, MCP Inspector, desktop apps. Anything else can
 * be added explicitly with the MCP_EXTRA_REDIRECT_URIS variable.
 */
const EXACT_REDIRECT_URIS = new Set([
  "https://claude.ai/api/mcp/auth_callback",
  "https://claude.com/api/mcp/auth_callback",
  "https://chatgpt.com/connector_platform_oauth_redirect",
]);

/** ChatGPT apps get a per-app callback: https://chatgpt.com/connector/oauth/<id>. */
const CHATGPT_APP_CALLBACK = /^\/connector\/oauth\/[A-Za-z0-9_-]{1,128}$/;

const LOOPBACK_HOSTS = new Set(["localhost", "127.0.0.1", "[::1]"]);

export function parseExtraRedirectUris(raw: string | undefined): string[] {
  return (raw ?? "")
    .split(",")
    .map((value) => value.trim())
    .filter(Boolean)
    .flatMap((value) => {
      try {
        return [new URL(value).toString()];
      } catch {
        return [];
      }
    });
}

export function isAllowedRedirectUri(value: unknown, extra: readonly string[] = []): boolean {
  if (typeof value !== "string" || value.length > 2048) return false;
  let url: URL;
  try {
    url = new URL(value);
  } catch {
    return false;
  }
  // RFC 6749 §3.1.2: no fragment. Credentials in a redirect URI are never legitimate.
  if (url.hash || url.username || url.password) return false;

  if (url.protocol === "http:") return LOOPBACK_HOSTS.has(url.hostname);
  if (url.protocol !== "https:") return false;

  if (extra.includes(url.toString())) return true;
  if (url.search) return false;
  if (EXACT_REDIRECT_URIS.has(`${url.origin}${url.pathname}`)) return true;
  return url.origin === "https://chatgpt.com" && CHATGPT_APP_CALLBACK.test(url.pathname);
}

function invalidRedirectUri(description: string): APIError {
  return new APIError("BAD_REQUEST", {
    error: "invalid_redirect_uri",
    error_description: description,
  });
}

/**
 * Better Auth `hooks.before`: rejects dynamic client registrations whose redirect URIs are
 * not on the allowlist. Runs before the endpoint, so nothing is written to D1.
 */
export function createRegistrationGuard(extraRedirectUris: string | undefined) {
  const extra = parseExtraRedirectUris(extraRedirectUris);
  return createAuthMiddleware(async (context) => {
    if (context.path !== "/oauth2/register") return;
    const body = (context.body ?? {}) as Record<string, unknown>;
    for (const field of ["redirect_uris", "post_logout_redirect_uris"] as const) {
      const uris = body[field];
      if (uris === undefined) continue;
      if (!Array.isArray(uris) || !uris.every((uri) => isAllowedRedirectUri(uri, extra))) {
        throw invalidRedirectUri(
          `${field} must be HTTPS URLs of a supported MCP client or loopback URLs.`,
        );
      }
    }
  });
}

/** Dynamic clients that never completed an authorization are removed after a week. */
export const UNUSED_CLIENT_MAX_AGE_MS = 7 * 24 * 60 * 60 * 1000;

/**
 * Deletes anonymous (dynamically registered) clients that were never used: no consent,
 * no access token and no refresh token. Foreign keys cascade to dependent rows. This keeps
 * unauthenticated registrations from filling the free-plan D1 database.
 */
export async function pruneUnusedDynamicClients(
  db: D1Database,
  now: number = Date.now(),
  maxAgeMs: number = UNUSED_CLIENT_MAX_AGE_MS,
): Promise<number> {
  const result = await db
    .prepare(
      `DELETE FROM oauthClient
       WHERE userId IS NULL
         AND typeof(createdAt) = 'text'
         AND createdAt < ?1
         AND clientId NOT IN (SELECT clientId FROM oauthConsent)
         AND clientId NOT IN (SELECT clientId FROM oauthAccessToken)
         AND clientId NOT IN (SELECT clientId FROM oauthRefreshToken)`,
    )
    // Better Auth stores timestamps as ISO-8601 UTC strings, which sort chronologically.
    .bind(new Date(now - maxAgeMs).toISOString())
    .run();
  return result.meta.changes ?? 0;
}
