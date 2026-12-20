"""Smoke tests for the FastMCP server entry point."""

from portalbyte_mcp.server import mcp


def test_fastmcp_server_is_constructed() -> None:
    assert mcp is not None
