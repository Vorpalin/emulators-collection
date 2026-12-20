# PortalByte MCP server

A Python [Model Context Protocol](https://modelcontextprotocol.io) server (stdio) for
PortalByte. It exposes emulator metadata and, when the owner explicitly allows it, control
of a running browser emulator session. See [`docs/MCP.md`](../docs/MCP.md) for the
architecture and security model.

## Requirements

- Python 3.11+ and [uv](https://docs.astral.sh/uv/)
- For gameplay tools: a PortalByte account and a running game in the web player

## Install and run

```bash
cd mcp-server
uv sync --locked
uv run portalbyte-mcp
```

Catalogue tools and resources work without any configuration.

## Use with an MCP host

Add the server to your host's MCP configuration, for example:

```json
{
  "mcpServers": {
    "portalbyte": {
      "command": "uv",
      "args": ["run", "--directory", "/absolute/path/to/emulators-collection/mcp-server", "portalbyte-mcp"],
      "env": {
        "PORTALBYTE_API_URL": "https://your-portalbyte-host.example",
        "PORTALBYTE_SESSION_COOKIE": "better-auth.session_token=..."
      }
    }
  }
}
```

To try it interactively:

```bash
npx @modelcontextprotocol/inspector uv run --directory mcp-server portalbyte-mcp
```

## Configure gameplay control

| Variable | Meaning |
| --- | --- |
| `PORTALBYTE_API_URL` | Origin of the PortalByte site/API (the `/api/emulator` prefix is added) |
| `PORTALBYTE_SESSION_COOKIE` | Your Better Auth session cookie, `name=value` |

The cookie is an **account credential**: keep it only in the MCP host's server-side
environment. Do not paste it into prompts, commit it, expose it to browser JavaScript or put
it in URLs. It is exchanged for a short-lived, single-use controller ticket, and control
runs under a renewable 30-second lease. Scoped OAuth/device authorization is planned and
should replace this before any hosted or multi-user use.

## Tools

Catalogue (also available as resources `portalbyte://systems` and
`portalbyte://systems/{system_id}`):

- `list_systems`, `get_system_info(system_id)`

Gameplay:

- `connect_to_session(session_id)`, `disconnect_from_session()`
- `press_button(action_id, pressed)`
- `advance_frames(frames)`, bounded to 1–300
- `set_paused(paused)`
- `read_runtime_event(timeout)`: command acknowledgements, frame events and notices such as
  `control.revoked` or `runtime.disconnected`; returns `status: "timeout"` when idle
- `get_screenshot(timeout)`, returned as an MCP image

First open a game in the player and press **Expose to MCP**; the session ID is then used
with `connect_to_session`. The server cannot create a browser runtime or read ROMs and
saves. To cut control at any time, press **Stop exposing to MCP** in the player. After a
revocation, disconnect or lost connection the server stops accepting commands until you call
`connect_to_session` again.

## Development

```bash
uv sync --locked --extra dev
uv run pytest
uv run ruff check .
uv lock --check
```

`tests/test_catalog.py` fails if `src/portalbyte_mcp/catalog.py` and
`web/src/emulator/systems.ts` disagree; update both when adding a system.
