# PortalByte Cloud API

Cloudflare Worker API for PortalByte. The frontend remains local-first: ROM binaries stay in IndexedDB and are never uploaded.

## Stack

- Hono on Cloudflare Workers
- Better Auth with Cloudflare D1
- D1 for account metadata, profiles, settings and library metadata
- R2 for battery saves and save-state payloads
- Resend for verification and password-reset email delivery

## Prerequisites

- Node.js 24
- A Cloudflare account on the Workers Free plan
- A Resend account on the Free plan
- A verified sending domain for production email delivery

Resend Free currently includes 3,000 transactional emails/month and 100/day. The Resend sandbox sender is suitable only for testing to the account owner's verified address. To send verification and reset messages to arbitrary PortalByte users, configure a domain you control and verify its DNS records with Resend. Domain registration may have a separate cost if you do not already own one.

## Local development

1. Install dependencies:

   ```sh
   npm install
   ```

2. Copy the local secret template:

   ```sh
   cp .dev.vars.example .dev.vars
   ```

3. Generate a secret and set `BETTER_AUTH_SECRET`, `BETTER_AUTH_URL=http://localhost:8787`, and `RESEND_API_KEY` in `.dev.vars`.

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

The D1 migrations are ordered: Better Auth's tables first, then PortalByte-owned tables.

## Production setup

Create the D1 database and R2 bucket, update `database_id` in `wrangler.jsonc`, and configure Worker secrets:

```sh
npx wrangler secret put BETTER_AUTH_SECRET
npx wrangler secret put BETTER_AUTH_URL
npx wrangler secret put RESEND_API_KEY
```

Set `APP_ORIGIN` to the exact production frontend origin and `RESEND_FROM` to an address on the domain verified with Resend. Apply migrations and deploy:

```sh
npm run db:migrate:remote
npm run deploy
```

Do not commit `.dev.vars`, API keys, auth secrets, real account data or Cloudflare credentials.

## API surface

- `GET /api/health`: liveness endpoint.
- `/api/auth/*`: Better Auth registration, email verification, login, logout and password-reset endpoints.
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

This is the initial backend foundation. Before production use, finish and test the complete frontend integration, account profile editing, synchronization conflict handling, API rate limiting, email templates, origin/CSRF checks, and end-to-end flows. The migration must not be merged until the full acceptance checklist in `docs/CLOUDFLARE_MIGRATION.md` passes.
