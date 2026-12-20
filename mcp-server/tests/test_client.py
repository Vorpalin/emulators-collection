"""Tests for the PortalByte controller client."""

from __future__ import annotations

from unittest.mock import AsyncMock

import pytest

from portalbyte_mcp.client import PortalByteClientError, PortalByteControllerClient


def make_client() -> PortalByteControllerClient:
    return PortalByteControllerClient(
        api_url="https://portalbyte.example",
        session_cookie="session=secret",
    )


def test_client_requires_an_authenticated_session_cookie() -> None:
    with pytest.raises(ValueError, match="session cookie"):
        PortalByteControllerClient(api_url="https://portalbyte.example", session_cookie=" ")


def test_client_requires_an_absolute_http_url() -> None:
    with pytest.raises(ValueError, match="absolute HTTP"):
        PortalByteControllerClient(api_url="portalbyte.example", session_cookie="session=secret")


def test_api_url_normalizes_to_emulator_api_prefix() -> None:
    client = make_client()
    assert client.api_origin == "https://portalbyte.example"
    assert client.api_prefix == "/api/emulator"
    assert client.api_url == "https://portalbyte.example/api/emulator"


def test_api_url_accepts_explicit_emulator_prefix() -> None:
    client = PortalByteControllerClient(
        api_url="https://portalbyte.example/api/emulator",
        session_cookie="session=secret",
    )
    assert client.api_prefix == "/api/emulator"


@pytest.mark.asyncio
async def test_commands_require_an_active_control_lease() -> None:
    with pytest.raises(PortalByteClientError, match="No active"):
        await make_client().press("A")


@pytest.mark.asyncio
async def test_frame_advancement_is_bounded_before_network_io() -> None:
    with pytest.raises(ValueError):
        await make_client().advance_frames(301)


@pytest.mark.asyncio
async def test_invalid_action_identifier_is_rejected_before_network_io() -> None:
    with pytest.raises(ValueError):
        await make_client().press("invalid action")


@pytest.mark.asyncio
async def test_screenshot_handles_binary_frame_arriving_before_ready_event() -> None:
    client = make_client()
    command_id = "00000000-0000-4000-8000-000000000001"
    image = b"\\x89PNG\\r\\n\\x1a\\nimage-bytes"
    client._send_command = AsyncMock(return_value=command_id)  # type: ignore[method-assign]
    client._events.put_nowait(image)
    client._events.put_nowait(
        {
            "message_type": "event",
            "session_id": "session",
            "event": {
                "kind": "screenshot.ready",
                "request_id": command_id,
                "frame_number": 12,
                "content_type": "image/png",
            },
        }
    )

    assert await client.request_screenshot() == image
