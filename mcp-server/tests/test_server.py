"""Tests for the MCP server registration and protocol surface."""

import pytest
from mcp import Client
from mcp.server import MCPServer

from portalbyte_mcp.server import mcp


@pytest.fixture
def anyio_backend() -> str:
    return "asyncio"


def test_server_uses_official_mcp_sdk() -> None:
    assert isinstance(mcp, MCPServer)


@pytest.mark.anyio
async def test_catalogue_tool_is_available_and_returns_systems() -> None:
    async with Client(mcp, raise_exceptions=True) as client:
        tools = await client.list_tools()
        assert {tool.name for tool in tools.tools} == {"list_systems", "get_system_info"}

        result = await client.call_tool("list_systems", {})
        assert not result.is_error
        assert "CHIP-8" in result.content[0].text

        missing = await client.call_tool("get_system_info", {"system_id": "unknown"})
        assert missing.is_error
        assert "Unknown system" in missing.content[0].text


@pytest.mark.anyio
async def test_catalogue_resources_are_available() -> None:
    async with Client(mcp, raise_exceptions=True) as client:
        resources = await client.list_resources()
        templates = await client.list_resource_templates()

        assert "portalbyte://systems" in {str(resource.uri) for resource in resources.resources}
        assert any(
            template.uri_template == "portalbyte://systems/{system_id}"
            for template in templates.resource_templates
        )

        result = await client.read_resource("portalbyte://systems/gameboy")
        assert "Game Boy" in result.contents[0].text
