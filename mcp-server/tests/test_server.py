"""Tests for the MCP server registration."""

from mcp.server import MCPServer

from portalbyte_mcp.server import mcp


def test_server_uses_official_mcp_sdk() -> None:
    assert isinstance(mcp, MCPServer)
