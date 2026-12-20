# PortalByte remote MCP implementation

This document records the implementation contract for the remote MCP endpoint in PR #198.
It deliberately separates OAuth authorization from MCP transport and keeps the emulator runtime
in the user's browser.

## Target architecture

- The existing Cloudflare Worker serves `POST /mcp` over Streamable HTTP.
- `createMcpHandler` from `agents/mcp/server` creates a fresh MCP SDK v2 server per request.
- Better Auth remains the only OAuth 2.1 authorization server, through `@better-auth/mcp`'s
  `mcp()` plugin. Do not add a second OAuth provider.
- The Worker validates access tokens with `requireMcpAuth` before invoking MCP tools.
- MCP tools use the verified token's `sub`, `client_id`, and `scope` claims. Never accept
  an owner ID or scope list supplied by MCP tool arguments.
- The handler resolves the requested session through `EMULATOR_SESSIONS`; the Durable Object
  independently checks the owner and active agent lease on every state-changing RPC.
- Browser runtime WebSockets remain connected to the Durable Object. The MCP request itself is
  stateless and does not open a controller WebSocket.

## Dependency alignment

The Cloud Worker currently pins `better-auth@1.7.31`. Keep the MCP plugin on the matching
Better Auth release line: `@better-auth/mcp@1.7.31`.

The Cloudflare Agents SDK provides `agents/mcp/server` as its stateless MCP SDK v2 adapter. This branch currently pins `agents@0.20.0`, `@modelcontextprotocol/server@2.0.0-beta.5`, and `zod@^4.6.7`; keep the tested package set aligned when upgrading. The lockfile is generated with Bun 1.5.0 rather than edited by hand.

Do not add `@better-auth/cimd` with its Node-only metadata fetcher to the Worker without first
providing a Workers-compatible SSRF-safe metadata fetch implementation. Client metadata URL
fetching must reject loopback, private, link-local and other special-use IP ranges, pin the
validated DNS result for the request, and reject redirects. Dynamic Client Registration remains
disabled unless a deliberate registration strategy is implemented and tested.

## Better Auth requirements

1. Add `jwt()` and `mcp({ resource, scopes, loginPage, consentPage })` to the existing
   Better Auth instance. The canonical resource is the public HTTPS URL ending in `/mcp`.
2. Configure the JWT plugin in OAuth-provider mode: disable its standalone `/token` route and
   disable the session JWT response header. This prevents a normal browser session JWT from
   being mistaken for an OAuth access token.
3. Use `requireMcpAuth(auth, handler, { resource })` at the `POST /mcp` boundary.
   The requested resource must exactly match the canonical resource used by `mcp()`.
4. Keep the existing Google sign-in configuration. MCP login and consent pages must reuse the
   application's Better Auth browser session and UI; MCP clients never receive the browser
   session cookie.
5. Generate and review Better Auth's complete schema migration for the OAuth client, access-token,
   refresh-token, consent, client-assertion and resource tables before applying it to D1.
   Do not hand-author an incomplete subset of the plugin schema. The reviewed `0002_better_auth_oauth.sql`
   migration has now been applied to production D1 and recorded in `d1_migrations`.

## Initial scopes and tool policy

Use narrow scopes and enforce them twice: first in `requireMcpAuth`, then in the tool's
authorization helper before any Durable Object RPC.

- `portalbyte:systems:read`: list supported systems and read public system metadata.
- `portalbyte:sessions:read`: read only sessions owned by the authenticated subject, runtime
  status and buffered events.
- `portalbyte:sessions:control`: acquire/renew/revoke the caller's agent lease, send bounded
  input/frame/pause commands, and request a screenshot.

Do not infer `sessions:control` from `sessions:read`. Do not expose arbitrary Durable Object
methods, arbitrary system IDs, unbounded frame counts, or raw storage keys as MCP arguments.

## HTTP and protocol behavior

- Mount the handler only at `POST /mcp`; do not expose a parallel unauthenticated route.
- Use `legacy: "reject"` unless compatibility with session-oriented legacy MCP clients is
  explicitly required.
- Return OAuth challenges from Better Auth unchanged, including `WWW-Authenticate`.
- Do not apply browser-cookie CORS assumptions to bearer-token MCP clients. If browser-based MCP
  clients are supported later, add a narrowly scoped origin policy separately.
- Keep MCP server construction request-local; do not share an `McpServer` instance across
  concurrent requests.

## Implementation and validation sequence

1. [x] Add the dependencies and regenerate the Bun lockfile with Bun 1.5.0.
2. [x] Add the Better Auth MCP/JWT plugins and apply the reviewed OAuth/JWT schema migration to production D1.
3. [x] Implement the authorization helper using verified token claims and exact scope checks.
4. [x] Implement read-only tools: `list_systems`, `get_system_info`, `get_session_status`,
   and `read_runtime_events`. A `list_sessions` tool is intentionally omitted because there is
   no owner-scoped session index.
5. [x] Add control tools: `connect_to_session`, `renew_control_lease`, `press_button`,
   `advance_frames`, `set_paused`, `get_screenshot`, and `disconnect_from_session`.
6. [x] Add Worker route and Durable Object ownership/lease tests; local tests and the CI workflow pass.
7. [ ] Validate OAuth discovery, authorization-code + PKCE, consent, token refresh/revocation
   and MCP Inspector against a local Worker before deploying.
8. [ ] Remove the transitional Python stdio server only after hosted remote MCP E2E tests pass.

## Deployment gate

Production D1 schema and canonical `MCP_RESOURCE_URL` are configured. Do not deploy or advertise
`/mcp` yet: OAuth discovery, a concrete managed-client registration strategy, authorization-code
+ PKCE/consent/refresh validation, MCP Inspector and the browser-runtime E2E flow remain deployment gates.


## Current implementation snapshot

The Worker now has a first implementation of the OAuth-protected `/mcp` route and stateless tools:

- `list_systems`, `get_system_info`: supported system catalogue and controls.
- `get_session_status`, `read_runtime_events`: owner-scoped session reads.
- `connect_to_session`, `renew_control_lease`, `disconnect_from_session`: lease lifecycle.
- `press_button`, `advance_frames`, `set_paused`, `get_screenshot`: bounded gameplay operations.

Every tool checks the relevant OAuth scope. Every session operation derives the owner from the verified `sub` claim and relies on the Durable Object's owner/lease checks. The MCP SDK receives the verified OAuth identity through its `authInfo` context. No list-all-sessions operation is exposed because the current storage layout has no owner-scoped index.

Completed: Bun lockfile regeneration, OAuth D1 schema migration, canonical public `MCP_RESOURCE_URL`, local tests and CI. The production D1 migration `0002_better_auth_oauth.sql` is applied and recorded. Still outstanding: choose and implement a client registration strategy (managed/pre-registered clients are the preferred first phase; DCR/CIMD remain disabled), then validate OAuth discovery, Authorization Code + PKCE, consent, refresh/revocation and MCP Inspector, followed by a browser-session E2E test. The Worker has not been deployed with this MCP implementation.
