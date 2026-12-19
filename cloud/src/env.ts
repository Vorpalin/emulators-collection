export interface Env {
  DB: D1Database;
  SAVES: R2Bucket;
  BETTER_AUTH_SECRET: string;
  BETTER_AUTH_URL: string;
  RESEND_API_KEY: string;
  RESEND_FROM: string;
  APP_ORIGIN: string;
}
