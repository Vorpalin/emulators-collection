import { env } from "cloudflare:workers";
import { describe, expect, it } from "vitest";
import { createAuth } from "../src/auth";
import {
  isAllowedRedirectUri,
  parseExtraRedirectUris,
  pruneUnusedDynamicClients,
  UNUSED_CLIENT_MAX_AGE_MS,
} from "../src/oauth-clients";

describe("dynamic client redirect URI allowlist", () => {
  it.each([
    "https://claude.ai/api/mcp/auth_callback",
    "https://claude.com/api/mcp/auth_callback",
    "https://chatgpt.com/connector_platform_oauth_redirect",
    "https://chatgpt.com/connector/oauth/AbC_123-xyz",
    "http://localhost:6274/oauth/callback/debug",
    "http://127.0.0.1:8787/callback",
    "http://[::1]:5000/callback",
  ])("accepts %s", (uri) => {
    expect(isAllowedRedirectUri(uri)).toBe(true);
  });

  it.each([
    "https://evil.example/api/mcp/auth_callback",
    "https://claude.ai.evil.example/api/mcp/auth_callback",
    "https://claude.ai/api/mcp/auth_callback?next=https://evil.example",
    "https://claude.ai/api/mcp/auth_callback#fragment",
    "https://claude.ai/other",
    "https://chatgpt.com/connector/oauth/",
    "https://chatgpt.com/connector/oauth/a/b",
    "http://claude.ai/api/mcp/auth_callback",
    "http://evil.example/callback",
    "http://localhost.evil.example/callback",
    "https://user:pass@claude.ai/api/mcp/auth_callback",
    "javascript:alert(1)",
    "myapp://callback",
    "not a url",
    "",
  ])("rejects %s", (uri) => {
    expect(isAllowedRedirectUri(uri)).toBe(false);
  });

  it("rejects non-strings", () => {
    expect(isAllowedRedirectUri(undefined)).toBe(false);
    expect(isAllowedRedirectUri(42)).toBe(false);
    expect(isAllowedRedirectUri({})).toBe(false);
  });

  it("allows operator-approved HTTPS redirect URIs only when listed exactly", () => {
    const extra = parseExtraRedirectUris(" https://app.example/cb , nonsense, https://other.example/cb ");
    expect(extra).toEqual(["https://app.example/cb", "https://other.example/cb"]);
    expect(isAllowedRedirectUri("https://app.example/cb", extra)).toBe(true);
    expect(isAllowedRedirectUri("https://app.example/cb2", extra)).toBe(false);
    expect(isAllowedRedirectUri("http://app.example/cb", extra)).toBe(false);
  });
});

function register(redirectUris: unknown) {
  const auth = createAuth(env);
  return auth.handler(
    new Request(new URL("/api/auth/oauth2/register", env.BETTER_AUTH_URL), {
      method: "POST",
      headers: { "Content-Type": "application/json", "cf-connecting-ip": "203.0.113.7" },
      body: JSON.stringify({
        client_name: "Test client",
        redirect_uris: redirectUris,
        token_endpoint_auth_method: "none",
        grant_types: ["authorization_code", "refresh_token"],
        response_types: ["code"],
        scope: "openid portalbyte:systems:read",
      }),
    }),
  );
}

describe("dynamic client registration endpoint", () => {
  it("registers a client with an allowed redirect URI", async () => {
    const response = await register(["https://claude.ai/api/mcp/auth_callback"]);
    expect(response.status).toBe(201);
    const client = await response.json<{ client_id: string; redirect_uris: string[] }>();
    expect(client.client_id).toBeTruthy();
    expect(client.redirect_uris).toEqual(["https://claude.ai/api/mcp/auth_callback"]);
  });

  it("rejects an unknown redirect host before writing anything", async () => {
    const before = await env.DB.prepare("SELECT COUNT(*) AS n FROM oauthClient").first<{ n: number }>();
    const response = await register(["https://evil.example/callback"]);
    expect(response.status).toBe(400);
    expect(await response.json()).toMatchObject({ error: "invalid_redirect_uri" });
    const after = await env.DB.prepare("SELECT COUNT(*) AS n FROM oauthClient").first<{ n: number }>();
    expect(after?.n).toBe(before?.n);
  });

  it("rejects a registration mixing allowed and disallowed redirect URIs", async () => {
    const response = await register([
      "https://claude.ai/api/mcp/auth_callback",
      "https://evil.example/callback",
    ]);
    expect(response.status).toBe(400);
  });
});

describe("pruning unused dynamic clients", () => {
  async function insertClient(clientId: string, createdAtMs: number, userId: string | null = null) {
    const createdAt = new Date(createdAtMs).toISOString();
    await env.DB.prepare(
      `INSERT INTO oauthClient (id, clientId, redirectUris, createdAt, userId)
       VALUES (?1, ?1, '["https://claude.ai/api/mcp/auth_callback"]', ?2, ?3)`,
    ).bind(clientId, createdAt, userId).run();
  }

  const exists = async (clientId: string) =>
    (await env.DB.prepare("SELECT 1 AS found FROM oauthClient WHERE clientId = ?1")
      .bind(clientId).first()) !== null;

  it("registered clients use the timestamp format the pruning query compares against", async () => {
    const response = await register(["http://localhost:9999/callback"]);
    const { client_id } = await response.json<{ client_id: string }>();
    const row = await env.DB.prepare(
      "SELECT createdAt, typeof(createdAt) AS kind, userId FROM oauthClient WHERE clientId = ?1",
    ).bind(client_id).first<{ createdAt: string; kind: string; userId: string | null }>();
    expect(row?.kind).toBe("text");
    expect(row?.createdAt).toMatch(/^\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}\.\d{3}Z$/);
    expect(row?.userId).toBeNull();
    // A freshly registered client must survive pruning.
    await pruneUnusedDynamicClients(env.DB);
    expect(await exists(client_id)).toBe(true);
  });

  it("removes only old, anonymous clients that were never used", async () => {
    const now = Date.now();
    const old = now - UNUSED_CLIENT_MAX_AGE_MS - 60_000;
    await env.DB.prepare(
      `INSERT OR IGNORE INTO user (id, name, email, emailVerified, createdAt, updatedAt)
       VALUES ('prune-user', 'Prune', 'prune@example.com', 1, ?1, ?1)`,
    ).bind(now).run();
    await insertClient("old-unused", old);
    await insertClient("recent-unused", now - 60_000);
    await insertClient("old-owned", old, "prune-user");
    await insertClient("old-consented", old);
    await env.DB.prepare(
      `INSERT INTO oauthConsent (id, clientId, userId, scopes, createdAt, updatedAt)
       VALUES ('consent-1', 'old-consented', 'prune-user', '["openid"]', ?1, ?1)`,
    ).bind(now).run();

    const removed = await pruneUnusedDynamicClients(env.DB, now);

    expect(removed).toBeGreaterThanOrEqual(1);
    expect(await exists("old-unused")).toBe(false);
    expect(await exists("recent-unused")).toBe(true);
    expect(await exists("old-owned")).toBe(true);
    expect(await exists("old-consented")).toBe(true);
  });
});

describe("scheduled cleanup", () => {
  it("runs the pruning job from the Worker's scheduled handler", async () => {
    const { createExecutionContext, createScheduledController, waitOnExecutionContext } =
      await import("cloudflare:test");
    const worker = (await import("../src/index")).default;
    const old = new Date(Date.now() - UNUSED_CLIENT_MAX_AGE_MS - 60_000).toISOString();
    await env.DB.prepare(
      `INSERT INTO oauthClient (id, clientId, redirectUris, createdAt)
       VALUES ('cron-old', 'cron-old', '[]', ?1)`,
    ).bind(old).run();

    const context = createExecutionContext();
    await worker.scheduled(createScheduledController(), env, context);
    await waitOnExecutionContext(context);

    expect(
      await env.DB.prepare("SELECT 1 AS found FROM oauthClient WHERE clientId = 'cron-old'").first(),
    ).toBeNull();
  });
});
