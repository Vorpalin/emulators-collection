import { betterAuth } from "better-auth";
import { jwt } from "better-auth/plugins";
import { mcp } from "@better-auth/mcp";
import { withCloudflare } from "better-auth-cloudflare";
import type { Env } from "./env";
import { createRegistrationGuard } from "./oauth-clients";

export const MCP_OAUTH_SCOPES = [
  "openid",
  "profile",
  "email",
  "offline_access",
  "portalbyte:systems:read",
  "portalbyte:sessions:read",
  "portalbyte:sessions:control",
] as const;

export function createAuthOptions(env: Env) {
  return {
    appName: "PortalByte",
    baseURL: env.BETTER_AUTH_URL,
    secret: env.BETTER_AUTH_SECRET,
    trustedOrigins: [env.APP_ORIGIN],
    // OAuth clients obtain access tokens from Better Auth's OAuth provider.
    // Never expose the JWT plugin's browser-session token endpoint/header.
    disabledPaths: ["/token"],
    // Open dynamic client registration is restricted to known MCP client redirect URIs.
    hooks: { before: createRegistrationGuard(env.MCP_EXTRA_REDIRECT_URIS) },
    plugins: [
      jwt({ disableSettingJwtHeader: true }),
      mcp({
        resource: env.MCP_RESOURCE_URL,
        // These are frontend routes, not Worker API routes. Keep them absolute:
        // Better Auth otherwise resolves relative paths against BETTER_AUTH_URL.
        loginPage: new URL("/login", env.APP_ORIGIN).toString(),
        consentPage: new URL("/oauth/consent", env.APP_ORIGIN).toString(),
        scopes: [...MCP_OAUTH_SCOPES],
        refreshTokenReuseInterval: 0,
        // DCR is the interoperable fallback for clients that do not use CIMD.
        // Registration alone grants no account access; authorization still requires consent.
        allowDynamicClientRegistration: true,
        allowUnauthenticatedClientRegistration: true,
        clientRegistrationDefaultApplicationType: "infer",
        clientRegistrationRequirePKCE: true,
        // New clients may request identity + systems-read by default.
        // Session-read and session-control are additional opt-in capabilities.
        clientRegistrationDefaultScopes: [
          "openid",
          "profile",
          "email",
          "offline_access",
          "portalbyte:systems:read",
        ],
        clientRegistrationAllowedScopes: [
          "portalbyte:sessions:read",
          "portalbyte:sessions:control",
        ],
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
        "/oauth2/register": { window: 60, max: 10 },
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
