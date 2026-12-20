import { oauthDeviceAuthorization, oauthProvider } from "@better-auth/oauth-provider";
import { betterAuth } from "better-auth";
import { jwt } from "better-auth/plugins";
import { withCloudflare } from "better-auth-cloudflare";
import type { Env } from "./env";

const MCP_OAUTH_SCOPES = [
  "systems:read",
  "sessions:read",
  "sessions:control",
  "sessions:screenshot",
  "offline_access",
] as const;

export function createAuthOptions(env: Env) {
  const oauthEnabled = env.MCP_OAUTH_ENABLED === "true";
  const emulatorResource = new URL("/api/emulator", env.APP_ORIGIN).toString();

  return {
    appName: "PortalByte",
    baseURL: env.BETTER_AUTH_URL,
    secret: env.BETTER_AUTH_SECRET,
    trustedOrigins: [env.APP_ORIGIN],
    socialProviders: {
      google: {
        clientId: env.GOOGLE_CLIENT_ID,
        clientSecret: env.GOOGLE_CLIENT_SECRET,
      },
    },
    ...(oauthEnabled
      ? {
          disabledPaths: ["/token"],
          plugins: [
            jwt({ disableSettingJwtHeader: true }),
            oauthProvider({
              loginPage: "/login",
              consentPage: "/oauth/consent",
              scopes: [...MCP_OAUTH_SCOPES],
              resources: [emulatorResource],
              allowDynamicClientRegistration: true,
              allowUnauthenticatedClientRegistration: true,
              clientRegistrationDefaultApplicationType: "native" as const,
              clientRegistrationDefaultScopes: [...MCP_OAUTH_SCOPES],
              clientRegistrationAllowedScopes: [...MCP_OAUTH_SCOPES],
              clientRegistrationDefaultResources: [emulatorResource],
              clientRegistrationAllowedResources: [emulatorResource],
              accessTokenExpiresIn: 15 * 60,
              refreshTokenExpiresIn: 30 * 24 * 60 * 60,
              rateLimit: {
                register: { window: 60, max: 5 },
                token: { window: 60, max: 20 },
              },
            }),
            oauthDeviceAuthorization(),
          ],
        }
      : {}),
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
