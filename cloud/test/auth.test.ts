import { env } from "cloudflare:workers";
import { describe, expect, it } from "vitest";
import { createAuthOptions } from "../src/auth";

describe("Better Auth configuration", () => {
  const baseEnv = {
    ...env,
    BETTER_AUTH_SECRET: "test-secret-with-at-least-32-characters",
    BETTER_AUTH_URL: "https://portalbyte.pages.dev",
    GOOGLE_CLIENT_ID: "google-client-id",
    GOOGLE_CLIENT_SECRET: "google-client-secret",
    APP_ORIGIN: "https://portalbyte.pages.dev",
  };

  const authOptions = () => createAuthOptions(baseEnv);

  it("configures Google as the only social sign-in provider", () => {
    const options = authOptions();
    expect(Object.keys(options.socialProviders)).toEqual(["google"]);
    expect(options).not.toHaveProperty("emailAndPassword");
    expect(options.trustedOrigins).toEqual(["https://portalbyte.pages.dev"]);
  });

  it("keeps the existing human authentication configuration unchanged by default", () => {
    const options = authOptions();
    expect("plugins" in options ? options.plugins : []).toHaveLength(0);
    expect(options).not.toHaveProperty("disabledPaths");
  });

  it("configures OAuth device authorization only when explicitly enabled", () => {
    const options = createAuthOptions({
      ...baseEnv,
      MCP_OAUTH_ENABLED: "true",
    });
    expect("disabledPaths" in options ? options.disabledPaths : []).toEqual(["/token"]);
    expect("plugins" in options ? options.plugins : []).toHaveLength(3);
  });

  it("uses database-backed rate limits for authentication endpoints", () => {
    expect(authOptions().rateLimit).toMatchObject({
      enabled: true,
      storage: "database",
      customRules: {
        "/sign-in/social": { window: 60, max: 10 },
        "/callback/:id": { window: 60, max: 20 },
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
    });
    expect(options.advanced.useSecureCookies).toBe(false);
  });
});
