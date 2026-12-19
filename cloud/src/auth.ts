
import { betterAuth } from "better-auth/minimal";
import { withCloudflare } from "better-auth-cloudflare";
import type { Env } from "./env";

export function createAuth(env: Env) {
  return betterAuth(
    withCloudflare(
      {
          d1Native: env.DB,
          autoDetectIpAddress: false,
          geolocationTracking: false,
      },
      {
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
        rateLimit: {
          enabled: true,
          window: 60,
          max: 100,
          storage: "database",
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
      },
    ),
  );
}
