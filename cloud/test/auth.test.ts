import { env } from "cloudflare:workers";
import { describe, expect, it } from "vitest";
import { createAuthOptions, MCP_OAUTH_SCOPES } from "../src/auth";

describe("Better Auth configuration", () => {
  const authOptions = () => createAuthOptions({
    ...env,
    BETTER_AUTH_SECRET: "test-secret-with-at-least-32-characters",
    BETTER_AUTH_URL: "https://portalbyte.pages.dev",
    GOOGLE_CLIENT_ID: "google-client-id",
    GOOGLE_CLIENT_SECRET: "google-client-secret",
    APP_ORIGIN: "https://portalbyte.pages.dev",
    MCP_RESOURCE_URL: "https://portalbyte-api.example.workers.dev/mcp",
  });

  it("declares the scopes supported by the MCP authorization server", () => {
    expect([...MCP_OAUTH_SCOPES]).toEqual([
      "openid",
      "profile",
      "email",
      "offline_access",
      "portalbyte:systems:read",
      "portalbyte:sessions:read",
      "portalbyte:sessions:control",
    ]);
  });

  it("configures Google as the only social sign-in provider", () => {
    const options = authOptions();
    expect(Object.keys(options.socialProviders)).toEqual(["google"]);
    expect(options).not.toHaveProperty("emailAndPassword");
    expect(options.trustedOrigins).toEqual(["https://portalbyte.pages.dev"]);
    const mcpPlugin = options.plugins.find((plugin) => plugin.id === "oauth-provider");
    expect(mcpPlugin).toBeDefined();
    expect(mcpPlugin?.options).toMatchObject({
      loginPage: "https://portalbyte.pages.dev/login",
      consentPage: "https://portalbyte.pages.dev/oauth/consent",
    });
  });

  it("configures the MCP OAuth provider and prevents browser session JWT exposure", () => {
    const options = authOptions();
    expect(options.disabledPaths).toContain("/token");
    // Better Auth's mcp() plugin is implemented by the OAuth Provider plugin.
    expect(options.plugins.map((plugin) => plugin.id)).toEqual(["jwt", "oauth-provider"]);
  });

  it("uses database-backed rate limits for authentication endpoints", () => {
    expect(authOptions().rateLimit).toMatchObject({
      enabled: true,
      storage: "database",
      customRules: {
        "/sign-in/social": { window: 60, max: 10 },
        "/callback/:id": { window: 60, max: 20 },
        "/oauth2/register": { window: 60, max: 10 },
      },
    });
  });

  it("enables secure cookies when the auth URL uses HTTPS", () => {
    expect(authOptions().advanced.useSecureCookies).toBe(true);
  });

  it("disables secure cookies when the auth URL uses HTTP", () => {
    const options = createAuthOptions({
      ...env,
      BETTER_AUTH_SECRET: "test-secret-with-at-least-32-characters",
      BETTER_AUTH_URL: "http://localhost:8787",
      GOOGLE_CLIENT_ID: "google-client-id",
      GOOGLE_CLIENT_SECRET: "google-client-secret",
      APP_ORIGIN: "http://localhost:5173",
      MCP_RESOURCE_URL: "http://localhost:8787/mcp",
    });
    expect(options.advanced.useSecureCookies).toBe(false);
  });
});
