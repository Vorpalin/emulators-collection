# PortalByte MCP

Remote HTTP implementation contract: [MCP remote implementation](./MCP-REMOTE-IMPLEMENTATION.md). architecture

PortalByte's MCP integration is an independent Python package in `mcp-server/`. It is an
adapter to PortalByte's session API, not another emulator implementation: it never reaches
into React, browser storage, ROMs or save files.

## Status

| Capability | State |
| --- | --- |
| Read-only catalogue tools and `portalbyte://systems` resources | Implemented |
| Shared control protocol v1 (JSON Schema, TypeScript and Pydantic bindings) | Implemented |
| Browser runtime bridge and **Expose to MCP** player action | Implemented |
| Cloudflare session manager, tickets, agent leases, WebSocket relay | Implemented |
| Python controller client and gameplay tools (stdio) | Implemented, authenticated with a session cookie |
| Durable Object RPCs for stateless MCP control, leases, event polling and screenshots | Implemented (initial RPC layer) |
| Remote TypeScript MCP endpoint and Better Auth OAuth integration | **Not started** (see [Authentication](#authentication)) |
| Player UI to grant, renew and revoke an agent lease | Not started |
| Remote (server-side) emulator runtime | Not started |

The Python package remains the only complete MCP transport today (**local, single-user stdio**).
The Durable Object now also exposes owner-checked RPC methods for a future stateless HTTP MCP
handler: snapshot reads, MCP-specific leases, command dispatch, bounded event polling and
one-time screenshot retrieval. These RPCs are groundwork only; no public MCP HTTP route exists
until Better Auth scopes are wired to the handler.

## Tools and resources

Read-only, no authentication:

- Tools `list_systems`, `get_system_info(system_id)`.
- Resources `portalbyte://systems` and `portalbyte://systems/{system_id}`.

Gameplay, requires a session exposed from the player:

- `connect_to_session(session_id)`, `disconnect_from_session()`
- `press_button(action_id, pressed)`, `advance_frames(frames)` (1–300), `set_paused(paused)`
- `read_runtime_event(timeout)`: next runtime event, or `status: "timeout"`. Notices such as
  `control.revoked`, `runtime.disconnected`, `connection.closed` and
  `control.renewal_failed` are delivered here; after one of them the client no longer
  accepts commands and `connect_to_session` must be called again.
- `get_screenshot(timeout)`: returned as an MCP image.

Expected failures (no session, revoked lease, rejected command, timeout, unknown system)
are reported to the agent as tool errors with an actionable message.

### Catalogue

The catalogue in `mcp-server/src/portalbyte_mcp/catalog.py` mirrors
`web/src/emulator/systems.ts` (ids, frame rates, extensions, actions and action labels, for
example Master System `START` is the console's *Pause* button). `tests/test_catalog.py`
parses `systems.ts` and fails when the two drift apart, so adding a system requires updating
both files.

## Shared runtime control protocol

The normative, language-neutral contract is `protocol/schema.json` (JSON Schema 2020-12),
version `1.0`.

- TypeScript wire types: `web/src/emulator/protocol.ts`
- Python validation models: `mcp-server/src/portalbyte_mcp/protocol.py`, checked against the
  schema by `mcp-server/tests/test_protocol.py`.

Commands are sent to a runtime; events are emitted by it. Each message carries the protocol
version, a unique ID, the session ID, a per-session sequence number and a timestamp.

Commands: `input` (press/release a declared action), `advance_frames` (1–300),
`set_paused`, `request_screenshot`. Events report readiness, status, command
acceptance/rejection, applied input, frame advancement, screenshot availability, runtime
errors and closure.

Screenshot bytes are never embedded in events. The browser sends the **binary frame first**
and the `screenshot.ready` metadata event afterwards; binary frames carry no identifier, so
the Python client allows one screenshot in flight, pairs the frame with the matching
`request_id`, and discards frames that arrive while no request is waiting.

### Safety invariants

- Runtimes reject unknown protocol versions and unknown fields.
- Sequence numbers increase monotonically per session and sender; the client only consumes a
  number once the frame was actually sent.
- Duplicate command IDs are idempotently rejected or return the original result.
- Frame advancement is bounded to 300 frames per command.
- Action identifiers are validated against the active system's declared actions.
- A runtime does not accept control without a valid, unexpired control lease.
- Lease revocation or expiry releases every input held by the agent.
- Binary screenshot frames are limited to 4 MiB.

## Architecture

```text
MCP client (any MCP host)
    |  stdio
    v
Python MCP server (mcp-server/)
    |  HTTPS (owner API)  +  WebSocket (controller, one-time ticket)
    v
Cloudflare Worker /api/emulator  ->  one Durable Object per browser session
    |  WebSocket (runtime, one-time ticket)
    v
Browser: BrowserRuntimeConnection -> BrowserRuntimeBridge -> EmulatorSession (WebAssembly)
```

ROMs and saves stay in browser storage. A Cloudflare Worker cannot host a persistent
emulator process, so a future remote runtime needs isolated infrastructure and a separate
cost evaluation.

### Cloud session manager

All routes are under `/api/emulator` and authenticated with the Better Auth session. The
owner ID is derived from that session, never chosen by the client.

| Route | Purpose |
| --- | --- |
| `POST /sessions` | Create a browser session for an allowlisted system |
| `GET /sessions/:id` | Read session metadata (owner only) |
| `POST /sessions/:id/runtime-ticket` | Rotate the 60-second runtime ticket (reconnect) |
| `GET /sessions/:id/runtime` | Browser runtime WebSocket |
| `POST /sessions/:id/controller-ticket` | Mint a one-time controller ticket |
| `GET /sessions/:id/controller` | Controller (agent) WebSocket |
| `POST` / `PUT` / `DELETE /sessions/:id/control-lease` | Grant, renew, revoke the agent lease |
| `DELETE /sessions/:id` | Close the session |

Tickets are random, short-lived, single-use bearer credentials. Only their SHA-256 hash is
stored. The runtime WebSocket checks the configured frontend origin and requires the
`portalbyte.runtime.v1` and `portalbyte.ticket.<ticket>` subprotocols; the controller uses
`portalbyte.controller.v1` and `portalbyte.controller-ticket.<ticket>`. The Durable Object
uses hibernatable WebSockets and an alarm for session expiry.

There is one controller and at most one agent lease per session. A lease lasts 30 seconds
and is renewed every 10 seconds by the Python client; controller disconnection and expiry
revoke it. The Durable Object validates command envelopes, enforces increasing sequences and
the frame bound, and relays events and binary frames separately. It also exposes RPC methods
for the forthcoming stateless MCP handler. These methods re-check the session owner internally,
create and renew a 30-second agent lease without requiring a controller WebSocket, validate
commands before forwarding them to the connected browser runtime, retain a bounded event buffer,
and retrieve screenshots by request ID. Screenshot retrieval is owner-checked and consumes the
stored frame so image data is not retained indefinitely. The existing Python controller path
continues to use its WebSocket and lease flow; the MCP RPC path is separate and does not change
the browser runtime or upload ROM/save data.

### Browser side

`web/src/emulator/browserRuntime.ts` routes protocol commands to the existing
`EmulatorSession` (it never creates a second emulator) with deterministic frame stepping and
PNG screenshots. `browserRuntimeConnection.ts` registers the runtime over its ticket,
reconnect-safe, and releases agent-held inputs when control is revoked. The player shows an
**Expose to MCP** button while a game runs; **Stop exposing to MCP** closes the socket and
deletes the server session. Tickets stay in memory and are never written to storage, URLs,
analytics or logs.

## Authentication

The MCP process authenticates owner API calls with a Better Auth session cookie from
`PORTALBYTE_SESSION_COOKIE`. The cookie is only used server-to-server: it is never sent to
the browser or placed in a WebSocket URL or subprotocol. It is nevertheless an **account
credential** and a short-lived one, so this mode is for trusted, local use only.

Consequences to keep in mind:

- Whoever holds the cookie can mint tickets and leases for the owner's sessions. The real
  consent gate today is the player's *Expose to MCP* action: without a registered runtime
  there is nothing to control.
- The player does not yet show who controls the game or offer a revoke-lease button;
  stopping the exposure is the way to cut control immediately.

A scoped OAuth 2.0 device-authorization flow (RFC 8628) is the intended replacement before
any hosted or multi-user deployment. It was deliberately **removed from this change**
because it was only scaffolded (no schema migration, trusted-client bootstrap, approval UI,
scope checks or Python device flow). It will land in its own pull request. Requirements to
carry over:

- Public native client provisioned server-side; no dynamic or unauthenticated registration.
- Tokens bound to the emulator API resource, scopes `systems:read`, `sessions:read`,
  `sessions:control`, `sessions:screenshot`, short-lived access tokens with refresh.
- Session cookies remain exclusively for browser sign-in.
- Migrations generated from the pinned Better Auth version and tested on a fresh D1.
- The client polls the OAuth token endpoint, not Better Auth's session-token endpoint.

## Testing

Automated (CI, job *Python MCP Server*):

- Catalogue drift against `systems.ts`; protocol models against `protocol/schema.json`.
- Controller client against an in-process fake control plane (HTTP API + WebSocket):
  ticket/lease flow, concurrent sequencing, screenshot ordering and stale frames, rejection,
  timeouts, revocation, runtime disconnect, socket close, failed lease renewal, bounded queue.
- Tool and resource surface, and a real stdio subprocess speaking the MCP protocol.

Manual end-to-end check (needs a deployed or `wrangler dev` Worker and a freely
distributable test ROM; not run in CI):

1. Sign in, start a game in the player and press **Expose to MCP**; note the session ID.
2. Start the server with `PORTALBYTE_API_URL` and `PORTALBYTE_SESSION_COOKIE` set, for example
   with MCP Inspector: `npx @modelcontextprotocol/inspector uv run --directory mcp-server portalbyte-mcp`.
3. Call `connect_to_session`, `advance_frames`, `press_button`, `get_screenshot`, then
   `disconnect_from_session`, and confirm the image renders and the lease is released.
4. Press **Stop exposing to MCP** while connected and confirm `read_runtime_event` reports
   the disconnect and further commands are refused.

## Roadmap

1. Add the remote TypeScript Streamable HTTP endpoint at `/mcp` to the existing Worker.
2. Integrate Better Auth's `mcp()` authorization server, JWT verification and explicit scopes.
3. Add player UI to display the active MCP controller and revoke its lease.
4. Add RPC and route tests, then validate the browser-to-MCP loop with MCP Inspector.
5. Remove the transitional Python MCP server after the remote implementation is complete.
