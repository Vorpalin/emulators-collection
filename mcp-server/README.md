# PortalByte MCP Server

Python MCP server for exposing PortalByte capabilities to AI assistants.

## Current scope

This first increment is deliberately read-only. It exposes the supported emulator
catalogue through an MCP tool and resources. It does **not** launch games, read ROMs,
control browser sessions, or create remote emulator sessions yet.

PortalByte currently keeps ROM files and save data in the user's browser. Browser
control and remote execution require explicit session APIs and authorization in the
PortalByte Cloud API; those are separate implementation steps.

## Requirements

- Python 3.11+
- [uv](https://docs.astral.sh/uv/)

## Setup

From this directory:

```sh
uv sync --extra dev
```

## Run locally (stdio)

```sh
uv run portalbyte-mcp
```

To inspect the server during development:

```sh
uv run mcp dev src/portalbyte_mcp/server.py
```

## Exposed MCP surface

### Tool

- `list_systems` and `get_system_info`: return the systems currently supported by PortalByte,
  their identifiers and accepted ROM file extensions.

### Resources

- `portalbyte://systems`: complete supported-system catalogue.
- `portalbyte://systems/{system_id}`: metadata for one supported system.

The catalogue is intentionally metadata-only. ROM contents, user libraries, save states
and account data are never exposed by this initial server.

## Development

```sh
uv run ruff check .
uv run pytest
```

See [the MCP architecture notes](../docs/MCP.md) for the planned browser and remote
runtime integration and the security boundaries.
