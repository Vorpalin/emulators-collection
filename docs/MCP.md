# PortalByte MCP

PortalByte lets an MCP client (Claude, ChatGPT, MCP Inspector, Claude Code…) discover the
supported emulator systems and, only when the owner explicitly allows it, play a game that is
running **in the owner's browser**. ROMs, saves and emulator state never leave the browser tab.

This is the single reference for the MCP integration. Operational details of the Worker live
in [`cloud/README.md`](../cloud/README.md).

## Status

| Capability | State |
| --- | --- |
| Remote MCP endpoint `POST /mcp` (Streamable HTTP, stateless) on the Cloudflare Worker | Implemented |
| OAuth 2.1 authorization server (Better Auth `mcp()`), PKCE, scopes, consent page | Implemented |
| Dynamic client registration with a redirect-URI allowlist and daily cleanup | Implemented |
| Browser runtime bridge, **Expose to MCP**, session ID display, lease banner and revoke | Implemented |
| Durable Object control plane (leases, command relay, events, screenshots) | Implemented |
| Local stdio Python server (`mcp-server/`) | Transitional, to be removed after the E2E checklist below passes |
| Client ID Metadata Documents (CIMD) | Deliberately disabled (see [Authentication](#authentication-and-authorization)) |
| Validation with MCP Inspector and real hosted clients | **Pending** (manual, see [Testing](#testing)) |
| Remote (server-side) emulator runtime | Not planned: Workers cannot host it for free |

## Architecture

```text
MCP client ──HTTPS, Bearer token──▶ Worker  POST /mcp  (stateless, one MCP server per request)
                                       │  Durable Object binding (owner + lease checked again)
                                       ▼
                         EmulatorSessionCoordinator  (one Durable Object per browser session)
                                       │  WebSocket (runtime, one-time ticket)
                                       ▼
        Browser: BrowserRuntimeConnection → BrowserRuntimeBridge → EmulatorSession (WebAssembly)
```

The MCP request is stateless. All state lives in the Durable Object, and the arguments carry
the session ID and lease ID, so any Worker instance can serve any request and nothing needs a
long-lived connection. The whole stack runs on the Workers Free plan.

### Protocol revisions

`createMcpHandler` is configured with `legacy: "stateless"`:

- Clients speaking **2026-07-28** send a per-request `_meta` envelope plus the
  `MCP-Protocol-Version`, `Mcp-Method` and `Mcp-Name` headers.
- Clients speaking **2025-11-25 or earlier** are served statelessly too (no session ID is
  issued, `GET` and `DELETE` answer 405). This matters: hosted clients are still rolling out the
  new revision, and `legacy: "reject"` would lock them out.

## Tools and scopes

Every tool declares its OAuth scope in `_meta.securitySchemes`. A valid token that lacks the
scope gets a tool error carrying an `insufficient_scope` challenge so the client can ask for
consent again. The owner is always taken from the verified token (`sub`); no tool accepts a user
ID, scope or client ID as an argument.

| Tool | Scope | Purpose |
| --- | --- | --- |
| `list_systems`, `get_system_info` | `portalbyte:systems:read` | Catalogue with actions and labels |
| `get_session_status`, `read_runtime_events` | `portalbyte:sessions:read` | Owned session state, buffered events after a cursor |
| `connect_to_session` | `portalbyte:sessions:control` | Take the 30-second control lease |
| `renew_control_lease` | `portalbyte:sessions:control` | Extend the lease (not renewed automatically) |
| `press_button`, `advance_frames` (1–300), `set_paused` | `portalbyte:sessions:control` | Bounded gameplay commands |
| `get_screenshot` | `portalbyte:sessions:control` | PNG of the current screen (4 MiB cap, 1–15 s timeout) |
| `disconnect_from_session` | `portalbyte:sessions:control` | Release the lease |

There is no tool that lists sessions: the owner copies the **MCP session ID** shown in the
player after pressing *Expose to MCP* and gives it to the agent.

The catalogue is derived from `web/src/emulator/systems.ts` (`cloud/src/catalog.ts`), so adding
a system to the player updates MCP automatically. The only hand-written part is the description
map, typed `Record<SystemId, string>` so the build fails if one is missing.

## Authentication and authorization

Better Auth is the only authorization server (`mcp()` plugin), at the issuer
`https://<frontend>/api/auth`, proxied by the Pages Function. The Worker verifies bearer tokens
with `requireMcpAuth`, checks the `resource` audience, and then each tool re-checks its scope.
Browser session cookies are used only for the website; MCP clients never see them, and a
session token is never accepted as an access token.

- Flow: authorization code with PKCE (S256), refresh tokens, consent page at `/oauth/consent`.
- Scopes: `openid profile email offline_access` plus the three `portalbyte:*` scopes above.
- Discovery: RFC 9728 protected-resource metadata on the MCP origin and RFC 8414 / OIDC
  metadata for the issuer, including path-inserted aliases.
- `MCP_RESOURCE_URL` is the canonical public URL ending in `/mcp`; see
  [`cloud/README.md`](../cloud/README.md); the route answers `421` for any other host, which is
  why Workers Builds preview URLs cannot be used to test `/mcp`.

### Dynamic client registration (DCR)

Hosted clients register themselves, so registration is open but constrained:

- Redirect URIs must be exactly one of the known hosted-client callbacks
  (`https://claude.ai/api/mcp/auth_callback`, `https://claude.com/api/mcp/auth_callback`,
  `https://chatgpt.com/connector_platform_oauth_redirect`,
  `https://chatgpt.com/connector/oauth/<id>`) or a **loopback** URL (`http://localhost`,
  `127.0.0.1`, `[::1]`, any port) as used by Claude Code and MCP Inspector. Anything else is
  rejected with `invalid_redirect_uri` before anything is written.
- To allow another client, set the optional `MCP_EXTRA_REDIRECT_URIS` variable (comma-separated
  exact HTTPS URIs). Review the client first.
- Registration is rate-limited (10 per minute per IP) and requires PKCE.
- A daily cron (03:17 UTC) deletes anonymous clients older than 7 days that never obtained a
  consent or token, so open registration cannot fill the free D1 database.
- The consent page shows the client-declared name (clearly marked as unverified), the
  redirect host, and highlights the control permission. Every authorization needs the owner's
  explicit consent.

### Why CIMD is off

Client ID Metadata Documents would make the server fetch an attacker-chosen URL. A correct
implementation must resolve once, reject special-use addresses, pin the peer while keeping the
TLS hostname, and refuse redirects. The Workers Fetch API does not expose the connected peer and
the TCP API cannot pin an IP with a separate TLS name, so the check would stay vulnerable to DNS
rebinding. Do not advertise CIMD until a Workers-safe transport exists. DCR is the fallback the
specification still supports.

## Control plane

All owner routes are under `/api/emulator` and use the Better Auth session; the owner ID is
derived from it. A Durable Object per session stores ownership, status, expiry and the hash of
the pending runtime ticket, and uses hibernatable WebSockets plus an alarm for expiry.

| Route | Purpose |
| --- | --- |
| `POST /sessions`, `GET /sessions/:id`, `DELETE /sessions/:id` | Create, read, close a browser session |
| `POST /sessions/:id/runtime-ticket`, `GET /sessions/:id/runtime` | One-time ticket and runtime WebSocket |
| `POST /sessions/:id/controller-ticket`, `GET /sessions/:id/controller` | Transitional Python controller socket |
| `POST` / `PUT` / `DELETE /sessions/:id/control-lease` | Owner/transitional lease grant, renew, revoke |

Tickets are random, short-lived and single-use; only their SHA-256 hash is stored.

**Leases.** At most one agent lease per session, 30 seconds, renewed by the agent with
`renew_control_lease`. The Durable Object validates owner, lease ID, controller identity
(`mcp-client:<client_id>`), command shape and frame bounds on every command. Lease revocation,
expiry or runtime disconnect tells the browser to release every input the agent was holding.

**Owner control.** While an agent holds the lease the player shows a banner with the client
identifier and a **Revoke control** button (`DELETE …/control-lease`). *Stop exposing to MCP*
closes the socket and deletes the session.

### Shared protocol

`protocol/schema.json` (JSON Schema 2020-12, version `1.0`) is the neutral contract between
the Durable Object and the browser; `web/src/emulator/protocol.ts` holds the TypeScript types.
Commands: `input`, `advance_frames` (1–300), `set_paused`, `request_screenshot`. Screenshot bytes
travel separately from events: binary frame first, `screenshot.ready` metadata afterwards, one
screenshot in flight, 4 MiB maximum.

## Security notes

- Tools never take identity from arguments; ownership is verified in the tool *and* again in the
  Durable Object.
- Scope checks are per tool; `sessions:control` is never inferred from `sessions:read`.
- Control requires the owner to have exposed the session from an open game; no exposed session
  means nothing to control.
- Open DCR is bounded by the redirect allowlist, the rate limit and the cleanup cron. The
  display name of a dynamic client is attacker-controlled, hence the unverified warning.
- Tokens are never logged or stored in the browser; tickets live in memory only.
- Known limit: the lease shows an opaque client identifier, not a verified application name.

## Testing

### Automated (CI)

- `cloud/test`: Worker routes and discovery, Durable Object RPCs, DCR redirect allowlist, client
  cleanup (including the cron entry point), and **every MCP tool** through the real handler:
  scope enforcement and step-up challenges, session ownership, lease lifecycle and bounds,
  identity never taken from arguments, both protocol eras.
- `web/tests`: runtime connection (tickets, leases, revocation, expiry, session ID), runtime
  bridge, OAuth helpers.
- `mcp-server/`: transitional Python server tests.

### Manual end-to-end (before merging or deploying)

Prerequisites: Node 24, a Google OAuth client allowing `http://localhost:5173` (origin) and
`http://localhost:8787/api/auth/callback/google` (redirect), your Google account in the OAuth
test users, and a freely distributable test ROM.

1. **Start the stack.**
   ```sh
   cd cloud && cp .dev.vars.example .dev.vars   # set BETTER_AUTH_SECRET and GOOGLE_CLIENT_SECRET
   npm install && npm run db:migrate:local && npm run dev      # Worker on :8787
   cd ../web && npm install && npm run dev                      # Vite on :5173
   ```
   `.dev.vars` must keep `BETTER_AUTH_URL=http://localhost:8787`,
   `APP_ORIGIN=http://localhost:5173` and `MCP_RESOURCE_URL=http://localhost:8787/mcp`.
2. **Discovery.**
   ```sh
   curl -i http://localhost:8787/mcp                                      # 401 + WWW-Authenticate
   curl http://localhost:8787/.well-known/oauth-protected-resource         # resource + issuer
   curl http://localhost:8787/api/auth/.well-known/oauth-authorization-server
   ```
   Expect `registration_endpoint`, `code_challenge_methods_supported` containing `S256`, and the
   three `portalbyte:*` scopes.
3. **Registration guard.**
   ```sh
   curl -s -X POST http://localhost:8787/api/auth/oauth2/register -H 'content-type: application/json' \
     -d '{"client_name":"curl","redirect_uris":["http://localhost:6274/oauth/callback"],"token_endpoint_auth_method":"none"}'
   # 201 with a client_id; the same call with "https://evil.example/cb" must return 400 invalid_redirect_uri
   ```
4. **OAuth with MCP Inspector.** Run `npx @modelcontextprotocol/inspector`, choose *Streamable
   HTTP*, URL `http://localhost:8787/mcp`, run the OAuth flow. Sign in with Google, check the
   consent page (name, redirect host, unverified notice, control scope highlighted), approve.
   Then list tools and call `list_systems`.
5. **Gameplay.** In the player, load the test ROM, press **Expose to MCP**, copy the session ID.
   In Inspector call `connect_to_session`, `advance_frames`, `press_button`, `get_screenshot`
   (the image must render), keeping the lease alive with `renew_control_lease` (30 s).
6. **Owner control.** While connected, click **Revoke control**: the next command must fail and
   the banner must disappear. Re-connect, then press **Stop exposing to MCP**: commands fail.
7. **Scopes and refresh.** Authorize again with only `systems:read` and confirm control tools
   return the `insufficient_scope` challenge. Let the access token expire and confirm refresh.
8. **Hosted clients** (after a protected deployment): Claude custom connector, ChatGPT developer
   mode, Claude Code (`claude mcp add --transport http portalbyte <url>`).

### Deployment gate

Do not advertise `/mcp` publicly until steps 2–7 pass locally, production secrets and
`MCP_RESOURCE_URL` are configured, and the D1 migrations are applied
(`npm run db:migrate:remote`).

## Transitional Python server

`mcp-server/` (stdio, session-cookie authentication) is kept only until the checklist above
passes. It duplicates the tools and relies on an account cookie, so it is not a supported
long-term path. Removing it deletes `mcp-server/`, the *Python MCP Server* CI job, the `uv`
Dependabot entry and the Python protocol bindings.

## Roadmap

1. Run the manual E2E checklist, then remove the Python server.
2. Hosted-client validation (Claude, ChatGPT) on a protected deployment.
3. Workers-safe CIMD transport, then deprecate open DCR.
4. A verified application name on the lease banner.
