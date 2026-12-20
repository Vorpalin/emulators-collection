"""Tests for the PortalByte controller client."""

from __future__ import annotations

import pytest

from portalbyte_mcp.client import PortalByteClientError, PortalByteControllerClient


def test_client_requires_an_authenticated_session_cookie() -> None:
    with pytest.raises(ValueError, match="session cookie"):
        PortalByteControllerClient(api_url="https://portalbyte.example", session_cookie=" ")


def test_client_requires_an_absolute_http_url() -> None:
    with pytest.raises(ValueError, match="absolute HTTP"):
        PortalByteControllerClient(api_url="portalbyte.example", session_cookie="session=secret")


def test_api_url_normalizes_to_emulator_api_prefix() -> None:
    client = PortalByteControllerClient(
        api_url="https://portalbyte.example",
        session_cookie="session=secret",
    )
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
    client = PortalByteControllerClient(
        api_url="https://portalbyte.example",
        session_cookie="session=secret",
    )
    with pytest.raises(PortalByteClientError, match="No active"):
        await client.press("A")


@pytest.mark.asyncio
async def test_frame_advancement_is_bounded_before_network_io() -> None:
    client = PortalByteControllerClient(
        api_url="https://portalbyte.example",
        session_cookie="session=secret",
    )
    with pytest.raises(ValueError):
        await client.advance_frames(301)


@pytest.mark.asyncio
async def test_invalid_action_identifier_is_rejected_before_network_io() -> None:
    client = PortalByteControllerClient(
        api_url="https://portalbyte.example",
        session_cookie="session=secret",
    )
    with pytest.raises(ValueError):
        await client.press("invalid action")
