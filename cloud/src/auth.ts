import { betterAuth } from "better-auth";
import { jwt } from "better-auth/plugins";
import { mcp } from "@better-auth/mcp";
import { withCloudflare } from "better-auth-cloudflare";
import type { Env } from "./env";

export function createAuthOptions(env: Env) {
  return {
    appName: "PortalByte",
    baseURL: env.BETTER_AUTH_URL,
    secret: env.BETTER_AUTH_SECRET,
    trustedOrigins: [env.APP_ORIGIN],
    // OAuth clients obtain access tokens from Better Auth's OAuth provider.
    // Never expose the JWT plugin's browser-session token endpoint/header.
    disabledPaths: ["/token"],
    plugins: [
      jwt({ disableSettingJwtHeader: true }),
      mcp({
        resource: env.MCP_RESOURCE_URL,
        loginPage: "/login",
        consentPage: "/oauth/consent",
        scopes: [
          "openid",
          "profile",
          "email",
          "offline_access",
          "portalbyte:systems:read",
          "portalbyte:sessions:read",
          "portalbyte:sessions:control",
        ],
        refreshTokenReuseInterval: 0,
      }),
    ],
    socialProviders: {
      google: {
        clientId: env.GOOGLE_CLIENT_ID,
        clientSecret: env.GOOGLE_CLIENT_SECRET,
      },
    },
    rateLimit: {
      enabled: true,
      window: 60,
      max: 100,
      storage: "database" as const,
      customRules: {
        "/sign-in/social": { window: 60, max: 10 },
        "/callback/:id": { window: 60, max: 20 },
      },
    },
    advanced: {
      ipAddress: {
        ipAddressHeaders: ["cf-connecting-ip"],
      },
      useSecureCookies: env.BETTER_AUTH_URL.startsWith("https://"),
    },
  };
}

export function createAuth(env: Env) {
  return betterAuth(
    withCloudflare(
      {
        d1Native: env.DB,
        autoDetectIpAddress: false,
        geolocationTracking: false,
      },
      createAuthOptions(env),
    ),
  );
}
