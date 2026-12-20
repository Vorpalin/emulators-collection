# PortalByte MCP architecture

PortalByte's MCP integration is developed as an independent Python package in
`mcp-server/`. It is an adapter to PortalByte capabilities, not another emulator
implementation.

## Current implementation

The initial MCP increment exposes only public, read-only emulator metadata:

- `list_systems` and `get_system_info` tools.
- `portalbyte://systems` and `portalbyte://systems/{system_id}` resources.
- Local stdio transport for MCP clients and development.

The catalogue mirrors `web/src/emulator/systems.ts`. Changes to supported systems
must update both catalogues until a shared generated manifest is introduced.

## Shared runtime control protocol

The normative, language-neutral contract is `protocol/schema.json` (JSON Schema
2020-12). Its current version is `1.0`.

Language bindings:
- TypeScript wire types: `web/src/emulator/protocol.ts`.
- Python validation models: `mcp-server/src/portalbyte_mcp/protocol.py`.

The protocol deliberately separates **commands** (sent to a runtime) from **events**
(emitted by a runtime). Both Browser Runtime and Remote Runtime must implement the
same contract; neither the MCP server nor the transport should contain emulator-
specific input mappings.

### Command envelope

Each command includes a protocol version, unique command ID, session ID, per-session
sequence number and timestamp. The command payload is one of:

- `input`: press or release a system action by its stable action identifier.
- `advance_frames`: advance a bounded batch of 1–300 frames.
- `set_paused`: pause or resume execution.
- `request_screenshot`: request a frame capture. The resulting event carries
  metadata only; image bytes are delivered separately by the future transport/API.

### Event envelope

Runtime events include a unique event ID, session ID, sequence number and timestamp.
The event payload reports readiness, session status, command acceptance/rejection,
applied input, frame advancement, screenshot availability, runtime errors or closure.

### Session and control ownership

`SessionDescriptor` identifies the selected runtime (`browser` or `remote`), its
lifecycle status, system and nominal frame rate. `ControlLease` represents temporary
control ownership by a user or an agent and includes an expiry time.

These are data contracts only. This increment does not create sessions, grant leases,
open WebSockets, or execute commands. Authentication, ownership checks, lease
arbitration, sequence enforcement and runtime lifecycle remain responsibilities of
the future Session Manager.

### Protocol safety invariants

- Runtime adapters reject unknown protocol versions and unknown fields.
- Sequence numbers are monotonically increasing per session and sender.
- Duplicate command IDs are idempotently rejected or return the original result.
- Frame advancement is bounded to 300 frames per command.
- Action identifiers are validated against the active system's declared actions.
- A runtime must not accept control without a valid, unexpired control lease.
- Screenshot bytes are not embedded in event messages.
- User input can revoke agent control; lease expiry must release all held inputs.

## Target architecture

The long-term design supports two execution modes behind one session abstraction:

1. **Browser runtime** — the emulator remains in the user's browser and receives
   authorized control messages through a session bridge.
2. **Remote runtime** — an isolated server-side runtime owns the emulator process and
   accepts the same normalized control commands.

The MCP server should call a PortalByte session API. It must not reach into React,
access browser storage directly, or implement emulator behavior itself.

```text
MCP clients
    |
    v
Python MCP server
    |
    v
PortalByte API / session manager
    |
    +---- Browser session bridge ---- WebAssembly emulator in browser
    |
    +---- Remote session adapter ---- isolated native emulator runtime
```

## Required contracts before gameplay tools

The following capabilities do not exist in the current Cloud API and are intentionally
not simulated by this implementation:

- Creating, listing, pausing and closing emulator sessions.
- Associating a browser runtime with an authenticated user session.
- Acquiring and revoking control of a browser session.
- Sending normalized button input and advancing frames.
- Returning screenshots from a browser or remote runtime.
- Starting and supervising remote emulator processes.
- Persisting remote save states.

The current web application is local-first: ROM binaries, save states and battery saves
stay in browser storage. The existing Cloud API handles authentication, profiles and
settings; it is not an emulator execution service.

## Security requirements

Gameplay integration must not be added until the session API enforces:

- User ownership checks on every session operation.
- Explicit control leases so the user can reclaim input from an agent.
- Bounded frame advancement, request rates, session lifetime and remote resource use.
- No cross-user access to ROMs, saves, screenshots or session metadata.
- Explicit authorization before an agent can control a user's active browser session.

Remote execution must use isolated runtimes and must not assume a Cloudflare Worker can
host a persistent emulator process. Runtime hosting and storage costs must be evaluated
separately from the existing local-first/free-tier deployment.

## Browser runtime bridge (phase 3, browser-side increment)

The web client now includes a browser-side command adapter:

- `web/src/emulator/browserRuntime.ts` routes protocol v1 commands to an existing
  `EmulatorSession`; it does not create a second emulator instance.
- `EmulatorSession.advanceFrames()` supports deterministic, bounded frame stepping
  (1–300 frames), temporarily pausing and restoring normal execution as needed.
- `EmulatorSession.captureScreenshot()` returns a PNG Blob. The bridge sends screenshot
  metadata through protocol events and passes image bytes to a separate callback.
- The bridge validates the session ID, protocol version, per-session sequence, declared
  system actions, frame bounds and the current unexpired agent control lease.
- Recent command IDs are cached so retries are idempotent. Held input must still be
  explicitly released by the controller; lease revocation handling belongs to the
  forthcoming runtime lifecycle/lease manager.

This is the **in-browser execution adapter**, not yet an end-to-end remote connection.
It is not currently wired into `PlayerPage`, does not register a browser with the Cloud
API, and does not open a WebSocket. The current backend has no authenticated runtime
registration or session endpoint. The bridge's lease provider must therefore be supplied
by a trusted integration layer; a client-provided lease object is not proof of identity
and must never replace server-side authorization.

The next networking increment must add authenticated browser registration, a server-issued
session/lease, a reconnecting WebSocket transport, lease revocation/expiry notifications,
and screenshot byte delivery. Only then should the MCP server expose gameplay tools.

## Cloud session manager (phase 3b)

The Cloudflare Worker now exposes an authenticated browser-session lifecycle backed by one
Durable Object per emulator session:

- `POST /api/emulator/sessions` creates a browser session for an allowlisted system.
- `GET /api/emulator/sessions/:sessionId` reads session metadata for its owner.
- `POST /api/emulator/sessions/:sessionId/runtime-ticket` rotates a short-lived runtime
  ticket for reconnect.
- `GET /api/emulator/sessions/:sessionId/runtime` upgrades to the browser runtime
  WebSocket.
- `DELETE /api/emulator/sessions/:sessionId` closes the session.

The Worker authenticates the user with Better Auth and derives the owner ID from that
session. The client cannot choose an owner ID. The Durable Object stores session ownership,
status, expiry and only the SHA-256 hash of a pending runtime ticket. A runtime ticket is
valid for 60 seconds and consumed on WebSocket connection. Reconnection requires an
authenticated ticket rotation. The Durable Object uses hibernatable WebSockets and an
alarm to expire sessions.

The browser runtime WebSocket checks the configured frontend origin and requires both
the `portalbyte.runtime.v1` and `portalbyte.ticket.<ticket>` subprotocols. The separate
controller WebSocket uses `portalbyte.controller.v1` and a one-time
`portalbyte.controller-ticket.<ticket>` credential. Both tickets are random, short-lived
bearer credentials; only SHA-256 hashes are persisted and each ticket is consumed once.

The owner can mint a controller ticket for a named controller, then explicitly grant it
a 30-second agent control lease after that controller connects. The owner can renew
the active lease before expiry or revoke it at any time. Only one controller and one
active agent lease are allowed per session; controller disconnection and lease expiry
also revoke it. The Durable Object sends
lease/revocation notifications to the runtime, validates controller command envelopes,
enforces monotonically increasing command sequences and bounded frame advancement, and
relays runtime events to the controller. Binary runtime frames are relayed separately
from JSON event envelopes and are limited to 4 MiB.

The player now offers an explicit **Expose to MCP** action while a game is running.
This creates an authenticated browser session, registers the runtime over its one-time
ticket, announces readiness and routes validated commands through `BrowserRuntimeBridge`.
The user can disconnect at any time; unexpected socket closure also cleans up the server
session. The browser consumes lease/revocation messages and releases agent-held inputs when
control is revoked.

The Python MCP server does not yet connect to the controller API, so this is a registered
waiting runtime, not yet end-to-end AI gameplay. Tickets stay in memory and are never
written to local storage, URLs, analytics or logs. ROMs and save states remain local.

## Planned increments

1. **MCP foundation** — Python package, stdio transport, catalogue tools/resources and CI.
2. **Shared control protocol** — versioned JSON Schema, TypeScript wire types, Python
   validation models and conformance tests.
3. **Browser runtime adapter** — deterministic browser-side command execution, bounded
   frame stepping and screenshot capture.
4. **Browser session lifecycle** — authenticated Worker API, one Durable Object per
   session, short-lived one-time runtime tickets and hibernatable WebSocket registration.
5. **Control plane foundation** — one-time controller tickets, owner-granted agent leases,
   command validation/relay and runtime event/binary-frame relay.
6. **MCP session client** — securely connect the Python MCP server to the authenticated
   PortalByte controller API without exposing long-lived credentials to the browser.
7. **Explicit control handoff UI** — let the user grant, renew and revoke the agent lease
   from the player, with clear indication of who currently controls the game.
8. **Remote runtime** — isolated emulator host and lifecycle management.
9. **Gameplay tools** — MCP tools for starting, controlling and observing a game.
10. **Agent gameplay validation** — bounded perception/action loop against a homebrew or
    freely distributable test ROM.


## Python MCP controller client (phase 6)

The Python package now includes an asynchronous client for the authenticated controller
API in `mcp-server/src/portalbyte_mcp/client.py`. It:

- Uses the Better Auth session cookie only for server-to-server HTTP requests.
- Exchanges that authenticated session for a one-time controller ticket.
- Opens the controller WebSocket using the ticket as a short-lived subprotocol.
- Requests an explicit agent lease and renews the 30-second lease periodically.
- Sends protocol v1 input, pause/resume, frame-advance and screenshot commands.
- Receives runtime event envelopes and binary screenshot payloads (maximum 4 MiB).
- Releases the lease on disconnect; server-side expiry remains the fallback if release fails.

The MCP server exposes `connect_to_session`, `press_button`, `advance_frames`,
`set_paused`, `get_screenshot` and `disconnect_from_session`, alongside the
read-only system catalogue tools. The screenshot tool returns an MCP image rather than
embedding binary data in JSON.

### Authentication configuration

The MCP process currently requires `PORTALBYTE_API_URL` and
`PORTALBYTE_SESSION_COOKIE` in its server-side environment. The cookie is never
forwarded to the browser or placed in a WebSocket URL. It is an account session
credential, however, so it must be protected like a password and should only be
configured in a trusted, local MCP host. A scoped OAuth/device authorization flow
is preferable before recommending hosted or multi-user MCP deployments.

The user must first enable **Expose to MCP** in the running player. The MCP client
cannot create a browser runtime, read ROMs, or access save data. The owner can revoke
the agent lease from PortalByte at any time.

The client and tools are implemented, but end-to-end gameplay still requires a live
PortalByte deployment, a browser session exposed from the player, and integration
testing with an MCP host. CI validates the Python package independently.


## OAuth device authorization rollout

The Cloud API now has a staged integration point for Better Auth's official OAuth
Provider and OAuth Device Authorization plugins. It is intentionally gated by
`MCP_OAUTH_ENABLED`, which remains `false` until the plugin database schema,
browser approval screen and bearer-token authorization checks are deployed together.
Do not enable the flag yet.

The target authorization contract is:

- RFC 8628 device authorization for local MCP clients; the user approves the request
  in an already-authenticated PortalByte browser.
- Public native OAuth clients registered through a PortalByte-managed flow; dynamic
  and unauthenticated client registration are deliberately disabled. This keeps the
  approval UI from trusting arbitrary client names or IDs.
- Clients are bound to the PortalByte emulator API resource and the scopes below.
- `systems:read`, `sessions:read`, `sessions:control`, and
  `sessions:screenshot`, plus `offline_access` for refresh-token issuance.
- 15-minute access tokens and 30-day refresh-token lifetime.
- Better Auth session cookies remain exclusively for browser sign-in. They are not
  forwarded to MCP clients or used as MCP API credentials.

The OAuth provider also disables the legacy browser-facing JWT `/token` endpoint
when enabled. This prevents a Better Auth session JWT from being confused with an
OAuth access token. The next implementation increment must add the generated D1
schema migration, the authenticated `/device` approval UI, resource-server scope
validation on emulator routes, and Python device-code polling before changing the
rollout flag.
### Trusted OAuth client provisioning (required before enabling the flow)

Disabling dynamic and unauthenticated registration does not create an OAuth client.
The device-code endpoint must reject unknown client IDs, so PortalByte needs an
explicit, server-side bootstrap for its first-party native MCP client. Provision that
client through Better Auth's server-only client-management API (or an audited
administrative migration), with a stable client ID, public-client authentication,
only the PortalByte emulator resource, and the minimum scopes required by the MCP
features it actually exposes. Never accept a client name or ID supplied by the MCP
process as proof that it is trusted.

The OAuth Provider and Device Authorization plugins add several tables and extend
Better Auth's device-code schema. Generate the migration from the exact pinned
Better Auth version with the Better Auth CLI, review the generated D1 SQL and foreign
keys against the existing schema, and test it against a fresh local D1 database before
applying it remotely. Do not hand-author a partial OAuth schema or enable
`MCP_OAUTH_ENABLED` while the migration and trusted-client bootstrap are absent.

The approval UI must resolve the pending device request for the authenticated browser
session and display the registered client identity, user code, requested scopes, and
resource. Approval and denial must be explicit; an unknown client must never receive
an enabled approval action. The MCP client must poll the OAuth token endpoint
`/oauth2/token`, not Better Auth's separate `/device/token` session-token endpoint.
