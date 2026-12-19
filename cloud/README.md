# PortalByte Cloud API

Cloudflare Worker API for PortalByte. The frontend remains local-first: ROM binaries stay in IndexedDB and are never uploaded.

## Stack

- Hono on Cloudflare Workers
- Better Auth with Google OAuth and Cloudflare D1
- D1 for account metadata, profiles, settings and library metadata
- R2 for battery saves and save-state payloads
- Cloudflare Pages for the frontend

## Prerequisites

- Node.js 24
- A Cloudflare account on the Workers Free plan
- A Google Cloud OAuth 2.0 Web application client for PortalByte

The Google OAuth consent screen is configured for External users in Testing mode. Add each account that needs to sign in to the OAuth test-user list until the application is ready for publication. Only the standard OpenID Connect scopes `openid`, `email` and `profile` are used.

## Local development

1. Install dependencies:

   ```sh
   npm install
   ```

2. Copy the local secret template:

   ```sh
   cp .dev.vars.example .dev.vars
   ```

3. Set a unique `BETTER_AUTH_SECRET` (at least 32 random bytes) and the Google OAuth client secret in `.dev.vars`. Keep the configured client ID and secret out of Git.

4. Create local D1/R2 resources and apply migrations:

   ```sh
   npx wrangler d1 create portalbyte-db
   npx wrangler r2 bucket create portalbyte-saves
   npm run db:migrate:local
   ```

5. Replace the placeholder D1 `database_id` in `wrangler.jsonc` with the ID returned by Wrangler, then run:

   ```sh
   npm run dev
   ```

The local OAuth client must allow `http://localhost:5173` as a JavaScript origin and `http://localhost:8787/api/auth/callback/google` as a redirect URI.

## Production setup

Create the D1 database and R2 bucket, update `database_id` in `wrangler.jsonc`, and configure Worker secrets:

```sh
npx wrangler secret put BETTER_AUTH_SECRET
npx wrangler secret put BETTER_AUTH_URL
npx wrangler secret put GOOGLE_CLIENT_ID
npx wrangler secret put GOOGLE_CLIENT_SECRET
```

Set `APP_ORIGIN` to the exact production frontend origin. Set `BETTER_AUTH_URL` to the deployed Worker origin (for example, its assigned `workers.dev` URL). Add the exact production callback `<worker-origin>/api/auth/callback/google` and the frontend origin to the Google OAuth client before enabling production sign-in.

Apply migrations and deploy:

```sh
npm run db:migrate:remote
npm run deploy
```

Do not commit `.dev.vars`, API keys, auth secrets, real account data or Cloudflare credentials.

## API surface

- `GET /api/health`: liveness endpoint.
- `/api/auth/*`: Better Auth Google OAuth sign-in, callback and session endpoints.
- `GET /api/account/me`: authenticated account/profile.
- `GET|PUT /api/account/settings`: authenticated settings.
- `GET|POST /api/account/games`: authenticated game metadata.
- `PATCH|DELETE /api/account/games/:gameId`: update/delete owned metadata.
- `/api/account/games/:gameId/states`: R2-backed save-state slots.
- `/api/account/games/:gameId/battery`: R2-backed battery RAM.

Every account endpoint derives the owner from the Better Auth session. Clients cannot select another owner or an arbitrary R2 object key.

## Free-tier safeguards

Keep the account on Workers Free and do not enable paid overages. Workers Free and D1 have daily quotas; R2 has included storage and operation quotas. Requests can fail after quotas are exhausted until they reset. Revisit provider pricing before deployment because free-tier limits can change.

## Current implementation status

This is the initial backend foundation. The frontend Google sign-in integration, full account synchronization, automated tests and end-to-end flows still need to be completed. The migration must not be merged until the full acceptance checklist in `docs/CLOUDFLARE_MIGRATION.md` passes.
