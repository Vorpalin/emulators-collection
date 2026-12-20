"""Tests for the MCP server registration."""

from portalbyte_mcp.server import mcp


def test_server_has_portalbyte_identity() -> None:
    assert mcp.name == "PortalByte"
