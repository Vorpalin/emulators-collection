import { betterAuth } from "better-auth/minimal";
import { withCloudflare } from "better-auth-cloudflare";
import type { Env } from "./env";
import { sendTransactionalEmail } from "./email";

export function createAuth(env: Env) {
  return betterAuth({
    ...withCloudflare(
      { d1Native: env.DB },
      {
        emailAndPassword: {
          enabled: true,
          requireEmailVerification: true,
          sendResetPassword: async ({ user, url }) => {
            await sendTransactionalEmail(env, {
              to: user.email,
              subject: "Reset your PortalByte password",
              text: `Use this link to reset your PortalByte password: ${url}`,
              html: `<p>You requested a password reset for PortalByte.</p><p><a href="${url}">Reset your password</a></p><p>If you did not request this, you can ignore this email.</p>`,
            });
          },
        },
        emailVerification: {
          sendOnSignUp: true,
          sendVerificationEmail: async ({ user, url }) => {
            await sendTransactionalEmail(env, {
              to: user.email,
              subject: "Verify your PortalByte email",
              text: `Verify your PortalByte email address: ${url}`,
              html: `<p>Welcome to PortalByte.</p><p><a href="${url}">Verify your email address</a></p>`,
            });
          },
        },
      },
    ),
    appName: "PortalByte",
    baseURL: env.BETTER_AUTH_URL,
    secret: env.BETTER_AUTH_SECRET,
    trustedOrigins: [env.APP_ORIGIN],
    rateLimit: {
      enabled: true,
      window: 60,
      max: 100,
      storage: "database",
      customRules: {
        "/sign-in/email": { window: 60, max: 5 },
        "/sign-up/email": { window: 60, max: 5 },
        "/forget-password": { window: 60, max: 3 },
        "/reset-password": { window: 60, max: 5 },
      },
    },
    advanced: {
      ipAddress: {
        ipAddressHeaders: ["cf-connecting-ip"],
      },
      useSecureCookies: env.BETTER_AUTH_URL.startsWith("https://"),
    },
  });
}
