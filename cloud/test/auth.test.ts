import { env } from "cloudflare:workers";
import { describe, expect, it, vi } from "vitest";

const { betterAuthMock, withCloudflareMock } = vi.hoisted(() => ({
  betterAuthMock: vi.fn((options: unknown) => ({ options })),
  withCloudflareMock: vi.fn(
    (_adapterOptions: unknown, authOptions: unknown) => authOptions,
  ),
}));

vi.mock("better-auth", () => ({ betterAuth: betterAuthMock }));
vi.mock("better-auth-cloudflare", () => ({
  withCloudflare: withCloudflareMock,
}));

import { createAuth } from "../src/auth";

describe("Better Auth configuration", () => {
  it("configures Google as the only social sign-in provider", () => {
    const auth = createAuth({
      ...env,
      BETTER_AUTH_SECRET: "test-secret-with-at-least-32-characters",
      BETTER_AUTH_URL: "https://portalbyte.pages.dev",
      GOOGLE_CLIENT_ID: "google-client-id",
      GOOGLE_CLIENT_SECRET: "google-client-secret",
      APP_ORIGIN: "https://portalbyte.pages.dev",
    });

    const options = (auth as unknown as { options: Record<string, unknown> })
      .options;

    expect(Object.keys(options.socialProviders as object)).toEqual(["google"]);
    expect(options.emailAndPassword).toBeUndefined();
    expect(options.trustedOrigins).toEqual(["https://portalbyte.pages.dev"]);
  });

  it("uses the D1 database adapter and database-backed rate limits", () => {
    createAuth({
      ...env,
      BETTER_AUTH_SECRET: "test-secret-with-at-least-32-characters",
      BETTER_AUTH_URL: "https://portalbyte.pages.dev",
      GOOGLE_CLIENT_ID: "google-client-id",
      GOOGLE_CLIENT_SECRET: "google-client-secret",
      APP_ORIGIN: "https://portalbyte.pages.dev",
    });

    expect(withCloudflareMock).toHaveBeenCalled();
    const [adapterOptions, authOptions] = withCloudflareMock.mock.calls.at(-1)!;
    expect(adapterOptions).toMatchObject({ d1Native: env.DB });
    expect(authOptions).toMatchObject({
      rateLimit: {
        enabled: true,
        storage: "database",
        customRules: {
          "/sign-in/social": { window: 60, max: 10 },
          "/callback/:id": { window: 60, max: 20 },
        },
      },
    });
  });

  it("enables secure cookies when the auth URL uses HTTPS", () => {
    createAuth({
      ...env,
      BETTER_AUTH_SECRET: "test-secret-with-at-least-32-characters",
      BETTER_AUTH_URL: "https://portalbyte.pages.dev",
      GOOGLE_CLIENT_ID: "google-client-id",
      GOOGLE_CLIENT_SECRET: "google-client-secret",
      APP_ORIGIN: "https://portalbyte.pages.dev",
    });

    const [, options] = withCloudflareMock.mock.calls.at(-1)!;
    expect(options).toMatchObject({
      advanced: { useSecureCookies: true },
    });
  });
});
