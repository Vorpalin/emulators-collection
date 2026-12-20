"""Tests for the MCP tool and resource surface."""

from __future__ import annotations

import json

import pytest
from fake_controller import SESSION_ID, FakeControlPlane
from mcp.server.mcpserver.exceptions import ToolError

import portalbyte_mcp.server as server

EXPECTED_TOOLS = {
    "list_systems",
    "get_system_info",
    "connect_to_session",
    "press_button",
    "advance_frames",
    "set_paused",
    "read_runtime_event",
    "get_screenshot",
    "disconnect_from_session",
}


@pytest.fixture(autouse=True)
def reset_controller():
    server._controller = None
    yield
    server._controller = None


async def test_server_registers_the_documented_tools() -> None:
    names = {tool.name for tool in await server.mcp.list_tools()}
    assert names == EXPECTED_TOOLS


async def test_server_registers_the_documented_resources() -> None:
    resources = {str(resource.uri) for resource in await server.mcp.list_resources()}
    templates = {str(item.uri_template) for item in await server.mcp.list_resource_templates()}
    assert "portalbyte://systems" in resources
    assert "portalbyte://systems/{system_id}" in templates


async def test_systems_resource_returns_the_catalogue() -> None:
    contents = await server.mcp.read_resource("portalbyte://systems/gameboy")
    payload = json.loads(next(iter(contents)).content)
    assert payload["id"] == "gameboy"
    assert "START" in payload["actions"]


async def test_unknown_system_lists_the_known_ones() -> None:
    with pytest.raises(ToolError, match="Known systems: .*chip8"):
        server.get_system_info("virtualboy")


async def test_gameplay_tools_require_a_connected_session() -> None:
    with pytest.raises(ToolError, match="connect_to_session"):
        await server.press_button("A")
    with pytest.raises(ToolError, match="connect_to_session"):
        await server.get_screenshot()


async def test_connect_rejects_invalid_session_ids_before_any_network_io() -> None:
    with pytest.raises(ToolError, match="valid UUID"):
        await server.connect_to_session("nope")


async def test_connect_requires_server_side_configuration(monkeypatch) -> None:
    monkeypatch.delenv("PORTALBYTE_API_URL", raising=False)
    monkeypatch.delenv("PORTALBYTE_SESSION_COOKIE", raising=False)
    with pytest.raises(ToolError, match="PORTALBYTE_API_URL"):
        await server.connect_to_session(SESSION_ID)


async def test_full_tool_flow_against_the_fake_control_plane(monkeypatch) -> None:
    plane = FakeControlPlane()
    await plane.start()
    try:
        monkeypatch.setattr(
            server.PortalByteControllerClient,
            "from_env",
            classmethod(lambda cls: plane.make_client()),
        )

        connection = await server.connect_to_session(SESSION_ID)
        assert connection.status == "connected" and connection.session_id == SESSION_ID

        sent = await server.press_button("A", True)
        assert sent.action_id == "A" and sent.pressed is True

        assert (await server.advance_frames(5)).frames == 5
        assert (await server.set_paused(True)).paused is True

        await plane.send_event({"kind": "frames.advanced", "frames": 5, "frame_number": 5})
        result = await server.read_runtime_event(timeout=2)
        assert result.status == "event" and result.event is not None
        assert result.event["event"]["kind"] == "frames.advanced"

        assert (await server.read_runtime_event(timeout=0.05)).status == "timeout"

        await plane.send_json({"message_type": "control.revoked"})
        notice = await server.read_runtime_event(timeout=2)
        assert notice.event is not None and notice.event["message_type"] == "control.revoked"
        with pytest.raises(ToolError, match="connect_to_session"):
            await server.press_button("A")

        assert (await server.disconnect_from_session()).status == "disconnected"
        assert (await server.disconnect_from_session()).status == "disconnected"
    finally:
        await plane.stop()
