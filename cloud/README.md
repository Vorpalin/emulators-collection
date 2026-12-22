# PortalByte Cloud API

Cloudflare Worker API for PortalByte. The application remains local-first: ROM binaries, save states and battery saves stay in the browser's local storage and are never uploaded.

## Stack

- Hono on Cloudflare Workers
- Better Auth with Google OAuth and Cloudflare D1
- D1 for authentication, profiles and account settings
- Cloudflare Pages for the frontend

R2 is intentionally not used in this first version. Cloud save synchronization is out of scope.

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

3. Set a unique `BETTER_AUTH_SECRET` (at least 32 random bytes) and the Google OAuth client secret in `.dev.vars`. Keep real secrets out of Git. Values in `.dev.vars` override the production `vars` of `wrangler.jsonc` during `npm run dev`, so `APP_ORIGIN` must be `http://localhost:5173` there.

4. Replace the placeholder D1 `database_id` in `wrangler.jsonc` with your D1 database ID, then apply migrations and run:

   ```sh
   npm run db:migrate:local
   npm run dev
   ```

Start the frontend with `npm run dev` in `web/` while the Worker runs: Vite forwards `/api` to `http://localhost:8787` (override with `VITE_DEV_API_ORIGIN`). Without the Worker, `/api` requests cannot be answered.

The simplest way to run everything is `./scripts/run.sh` from the repository root. In dev mode it applies the local D1 migrations, starts the Worker on `http://localhost:8787` (`npm run dev:docker`, which listens on all interfaces so that the container can reach it through `host.docker.internal`), then starts the Vite container, and stops both on Ctrl+C. It needs `cloud/.dev.vars` and installs the Worker dependencies on first use. Pass `--no-worker` to run the Worker yourself.

The local OAuth client must allow `http://localhost:5173` as a JavaScript origin and `http://localhost:8787/api/auth/callback/google` as a redirect URI.

## Production setup

Set the D1 database ID in `wrangler.jsonc`.

The non-secret values `APP_ORIGIN`, `BETTER_AUTH_URL` and `GOOGLE_CLIENT_ID` are declared as `vars` in `wrangler.jsonc`. Do not also create Worker secrets with these names: a name cannot be both a variable and a secret, and the deployment fails on the conflict. Only the two real secrets are configured from the `cloud` directory:

```sh
npx wrangler secret put BETTER_AUTH_SECRET
npx wrangler secret put GOOGLE_CLIENT_SECRET
```

Set `APP_ORIGIN` to the exact production frontend origin and `BETTER_AUTH_URL` to `https://portalbyte.pages.dev`. The Pages Function at `/api/*` proxies requests to the Worker so auth cookies are first-party on the frontend origin. It reads the Worker URL from the `API_ORIGIN` environment variable of the Cloudflare Pages project. For the production PortalByte Worker, set `API_ORIGIN=https://portalbyte-api.alexis-mialon69.workers.dev` in both the **Production** and **Preview** environments of the `portalbyte` Pages project. Keep this value configured whenever the Pages project is recreated; requests fail with a 500 until it is set. Changing the project variable applies to subsequent deployments, so redeploy Pages after changing it. Add `https://portalbyte.pages.dev/api/auth/callback/google` and `https://portalbyte.pages.dev` to the Google OAuth client's authorized redirect URIs and JavaScript origins before enabling production sign-in. Remove the old `workers.dev` callback URI once the new flow is verified.

When the Worker is built by Cloudflare Workers Builds, set the project's root directory to `cloud`.

Apply migrations and deploy:

```sh
npm run db:migrate:remote
npm run deploy
```

Do not commit `.dev.vars`, API keys, auth secrets, real account data or Cloudflare credentials.

## Worker API tests

The Worker test suite runs against the Cloudflare Workers runtime with an isolated local D1 database. It applies the committed D1 migrations and never connects to the production database or Google OAuth.

Install dependencies and run the checks from this directory:

```sh
npm install --no-package-lock
npm run typecheck
npm test
```

The suite covers:

- Worker health, routing, JSON error handling and CORS/preflight behavior.
- Better Auth configuration: Google-only social sign-in, D1 adapter, trusted origin, secure cookies and database-backed rate-limit configuration.
- Account authentication gates, profile creation, default settings and partial updates.
- Rejection of missing/foreign origins, malformed JSON and invalid or oversized settings.
- Isolation between users and D1 constraints, migrations and cascading deletes.

OAuth is not completed against Google's live servers in CI. The auth handler/session boundary is isolated in API tests; the live Google redirect/callback remains a deployment smoke test.

## Emulator runtime sessions

The authenticated emulator session API coordinates a browser runtime without uploading ROMs
or save data:

- `POST /api/emulator/sessions` creates a one-hour browser session for a supported
  `system_id` and returns a one-time runtime ticket.
- `GET /api/emulator/sessions/:sessionId` returns the session only to its owning account.
- `POST /api/emulator/sessions/:sessionId/runtime-ticket` rotates the short-lived,
  one-time browser connection ticket.
- `GET /api/emulator/sessions/:sessionId/runtime` upgrades to the browser runtime WebSocket
  using `portalbyte.runtime.v1` and `portalbyte.ticket.<ticket>`.
- `POST /api/emulator/sessions/:sessionId/controller-ticket` mints a one-time controller
  ticket for a named agent, after the browser runtime is connected.
- `GET /api/emulator/sessions/:sessionId/controller` upgrades to the controller WebSocket
  using `portalbyte.controller.v1` and `portalbyte.controller-ticket.<ticket>`.
- `POST /api/emulator/sessions/:sessionId/control-lease` grants the connected agent a
  30-second control lease; `PUT` renews the active lease and `DELETE` revokes it immediately.
- `DELETE /api/emulator/sessions/:sessionId` closes the session.

A per-session Durable Object stores ownership, status, expiry and the SHA-256 hash of the
pending runtime ticket. Tickets expire after 60 seconds and are consumed on successful
WebSocket upgrade; reconnecting requires an authenticated ticket rotation. The Durable
Object uses the WebSocket Hibernation API and an alarm to expire abandoned sessions.

The controller socket accepts versioned command envelopes only while the matching
controller holds the active lease. The Durable Object validates command IDs, session IDs,
sequence numbers, command payloads and frame bounds before relaying to the runtime.
Runtime event envelopes are relayed back to the controller; binary screenshot payloads
travel separately and are capped at 4 MiB. Lease expiry, controller disconnect and explicit
owner revocation notify the runtime so its adapter can release held input.

The player now exposes an explicit **Expose to MCP** opt-in while a game is
running. It creates an authenticated browser session, connects the runtime WebSocket,
announces runtime readiness and routes validated controller commands through
`BrowserRuntimeBridge`. The user can disconnect at any time; this closes the socket and
deletes the server session. Unexpected disconnects also trigger server-side session cleanup.

The remote TypeScript MCP endpoint uses the same browser runtime and Durable Object control plane
through stateless owner-checked RPCs. ROMs and emulator state remain in the browser and are never uploaded.

## API surface

- `GET /api/health`: liveness endpoint.
- `/api/auth/*`: Better Auth Google OAuth sign-in, callback and session endpoints, proxied through Pages to the Worker.
- `GET /api/account/me`: authenticated account/profile.
- `GET|PUT /api/account/settings`: authenticated account settings. `PUT` requires an `Origin` header equal to `APP_ORIGIN`, a JSON object body, and `key_bindings` of at most 8 KiB.

Every account endpoint derives the owner from the Better Auth session. Browser data such as ROMs and emulator saves is not sent to this API.

## Free-tier safeguards

Keep the account on Workers Free and D1 Free. Do not enable paid overages or add R2. D1 and Workers enforce their free-tier quotas; requests may be limited when quotas are exhausted. Re-check provider pricing before deployment because quotas can change.

## Current implementation status

The Worker API now has automated runtime tests for its HTTP surface, Better Auth configuration, account routes and D1 schema. Live Google OAuth and the deployed Pages-to-Worker cookie flow still require a smoke test against the Cloudflare preview before merging. Do not merge until the acceptance checklist in `docs/CLOUDFLARE_MIGRATION.md` passes.


## Remote MCP endpoint

The Worker exposes an OAuth-protected Streamable HTTP endpoint at `POST /mcp`. Better Auth is the
OAuth 2.1 authorization server through `@better-auth/mcp`; the Cloudflare Agents SDK serves the
stateless MCP protocol. `MCP_RESOURCE_URL` is the exact public HTTPS `/mcp` resource identifier.

The Worker publishes RFC 9728 Protected Resource Metadata at
`/.well-known/oauth-protected-resource` (and the path-inserted alias). Better Auth publishes
OAuth Authorization Server Metadata and OpenID Connect discovery under the
`https://portalbyte.pages.dev/api/auth` issuer. Cloudflare Pages also proxies the issuer-path-inserted
well-known aliases to the Worker.

RFC 7591 Dynamic Client Registration is enabled as an interoperability fallback for MCP clients
that do not use CIMD. Redirect URIs are restricted to the Claude and ChatGPT callbacks and
loopback URLs (add others with `MCP_EXTRA_REDIRECT_URIS`), and a daily cron trigger deletes
anonymous clients that were never authorized after 7 days. Anonymous registration is
rate-limited, PKCE remains required, and the
registered client scope ceiling includes identity and systems-read plus the separately declared
session-read and session-control permissions. Registration does not grant account access: the user
must still authenticate and consent. CIMD is not enabled until a Workers-safe SSRF-resistant
metadata fetch transport can resolve once, reject special-use IP addresses, pin the approved peer
with correct TLS hostname verification, and refuse redirects.

Every MCP tool declares its OAuth requirements in `_meta.securitySchemes`. When a valid token
lacks a tool's additional scope, the tool returns an MCP error result with
`_meta["mcp/www_authenticate"]` so clients can request step-up authorization. The initial
unauthenticated challenge asks only for systems-read; session scopes are requested when needed.

The tools cover system metadata, owner-scoped session status/events, explicit agent lease
acquisition/renewal/release, bounded input/frame/pause commands, and screenshots. Sessions and ROMs
remain in the browser; the Worker stores only control-plane metadata and transient screenshot data.

Clients using protocol revision 2025-11-25 or earlier are served statelessly alongside
2026-07-28. The full architecture, security model and the manual end-to-end checklist required
before deployment are in [`docs/MCP.md`](../docs/MCP.md). Note that preview URLs cannot serve
`/mcp`: the route only accepts the canonical `MCP_RESOURCE_URL` host.

The production D1 OAuth migration is already applied and verified. Do not deploy the Worker or
advertise the hosted MCP endpoint until the OAuth and browser-runtime acceptance tests pass.
