# PortalByte MCP server

PortalByte provides a Python Model Context Protocol server for emulator metadata and
explicitly authorized browser-session control.

## Requirements

- Python 3.11+
- uv
- A PortalByte account and a running browser emulator session
- A session exposed through the player UI

## Install and run

~~~bash
cd mcp-server
uv sync
uv run portalbyte-mcp
~~~

## Configure the controller client

The MCP process needs the PortalByte API URL and the Better Auth session cookie:

~~~bash
export PORTALBYTE_API_URL="https://your-portalbyte-host.example"
export PORTALBYTE_SESSION_COOKIE="better-auth.session_token=..."
uv run portalbyte-mcp
~~~

Keep the cookie secret. Configure it in the MCP host's server environment; do not
paste it into prompts, commit it, expose it to browser JavaScript, or add it to
WebSocket URLs. The client exchanges it for a short-lived, single-use controller
ticket and then connects with a renewable 30-second control lease.

## Tools

Read-only tools:

- list_systems
- get_system_info

Gameplay tools:

- connect_to_session(session_id)
- press_button(action_id, pressed)
- advance_frames(frames), bounded to 1–300
- set_paused(paused)
- read_runtime_event(timeout), for command acknowledgements and frame events
- get_screenshot(), returned as an MCP image
- disconnect_from_session()

The user must first expose the running browser session from the player UI. The
MCP server cannot create a browser runtime or access ROMs and save files. The
user can revoke control at any time.

## Development

~~~bash
uv sync --extra dev
uv run pytest
uv run ruff check .
~~~
