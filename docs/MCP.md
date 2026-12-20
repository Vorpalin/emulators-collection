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
not simulated by this first increment:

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

## Planned increments

1. **MCP foundation** — Python package, stdio transport, catalogue tools/resources and CI.
2. **Shared control protocol** — typed command/event schemas and runtime-neutral session
   contracts.
3. **Browser runtime bridge** — authenticated browser registration, WebSocket control,
   screenshot retrieval and user/agent control arbitration.
4. **Remote runtime** — isolated emulator host, lifecycle management and durable save
   state storage.
5. **Gameplay tools** — session creation, input, frame advancement, screenshots, pause,
   resume and save-state operations.
6. **Agent gameplay validation** — bounded perception/action loop against a homebrew or
   freely distributable test ROM.
