"""End-to-end MCP protocol test over a real stdio subprocess.

This is the automated counterpart of checking the server with MCP Inspector.
"""

from __future__ import annotations

import os
import sys

import pytest
from fake_controller import SESSION_ID
from mcp.client import Client
from mcp.client.stdio import StdioServerParameters


@pytest.fixture
def stdio_params() -> StdioServerParameters:
    env = {key: value for key, value in os.environ.items() if not key.startswith("PORTALBYTE_")}
    return StdioServerParameters(command=sys.executable, args=["-m", "portalbyte_mcp"], env=env)


async def test_server_speaks_mcp_over_stdio(stdio_params: StdioServerParameters) -> None:
    async with Client(stdio_params) as client:
        tools = {tool.name for tool in (await client.list_tools()).tools}
        assert {"list_systems", "get_system_info", "connect_to_session", "get_screenshot"} <= tools

        systems = await client.call_tool("get_system_info", {"system_id": "nes"})
        assert not systems.is_error
        assert systems.structured_content["id"] == "nes"

        unknown = await client.call_tool("get_system_info", {"system_id": "virtualboy"})
        assert unknown.is_error

        resources = {str(r.uri) for r in (await client.list_resources()).resources}
        assert "portalbyte://systems" in resources


async def test_gameplay_requires_server_side_configuration(
    stdio_params: StdioServerParameters,
) -> None:
    async with Client(stdio_params) as client:
        result = await client.call_tool("connect_to_session", {"session_id": SESSION_ID})
        assert result.is_error
        assert "PORTALBYTE_API_URL" in result.content[0].text
