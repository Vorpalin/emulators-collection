"""MCP server entry point and read-only catalogue capabilities."""

import json

from mcp.server import MCPServer
from mcp.server.mcpserver.exceptions import ResourceError, ToolError

from portalbyte_mcp.catalog import get_system, list_supported_systems

mcp = MCPServer(
    "PortalByte",
    instructions=(
        "PortalByte provides metadata about supported retro gaming systems. "
        "This initial server is read-only: it cannot launch games or access ROMs, "
        "browser sessions, user libraries, or save data."
    ),
)


@mcp.tool()
def list_systems() -> list[dict[str, object]]:
    """List the emulator systems supported by PortalByte and their ROM extensions."""

    return list_supported_systems()


@mcp.tool()
def get_system_info(system_id: str) -> dict[str, object]:
    """Get public metadata for one system using its PortalByte identifier."""

    system = get_system(system_id)
    if system is None:
        supported_ids = [item["id"] for item in list_supported_systems()]
        raise ToolError(
            f"Unknown system '{system_id}'. Supported identifiers: {', '.join(supported_ids)}"
        )
    return system


@mcp.resource("portalbyte://systems")
def systems_resource() -> str:
    """Read the complete public catalogue of supported emulator systems."""

    return json.dumps(list_supported_systems(), indent=2)


@mcp.resource("portalbyte://systems/{system_id}")
def system_resource(system_id: str) -> str:
    """Read public metadata for a single supported emulator system."""

    system = get_system(system_id)
    if system is None:
        raise ResourceError(f"Unknown PortalByte system: {system_id}")
    return json.dumps(system, indent=2)
