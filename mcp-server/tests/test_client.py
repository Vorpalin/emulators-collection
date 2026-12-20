"""Tests for the PortalByte controller client."""

from __future__ import annotations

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


# --- Behaviour against an in-process fake control plane -------------------------------

import asyncio  # noqa: E402
from uuid import UUID  # noqa: E402

import pytest_asyncio  # noqa: E402
from fake_controller import SESSION_ID, FakeControlPlane, wait_until  # noqa: E402

PNG = b"\x89PNG\r\n\x1a\nimage-bytes"


@pytest_asyncio.fixture
async def plane():
    plane = FakeControlPlane()
    await plane.start()
    try:
        yield plane
    finally:
        await plane.stop()


async def connected_client(plane: FakeControlPlane, **kwargs) -> PortalByteControllerClient:
    client = plane.make_client(**kwargs)
    await client.connect(SESSION_ID)
    return client


async def serve_screenshot(plane: FakeControlPlane, envelope: dict) -> None:
    if envelope["command"]["kind"] != "request_screenshot":
        return
    await plane.send_binary(PNG)  # The browser bridge sends the bytes first.
    await plane.send_event(
        {
            "kind": "screenshot.ready",
            "request_id": envelope["command_id"],
            "frame_number": 12,
            "content_type": "image/png",
        }
    )


async def test_connect_acquires_ticket_and_lease_then_releases_on_close(plane) -> None:
    client = await connected_client(plane)
    assert client.connected
    assert client.session_id == UUID(SESSION_ID)

    await client.close()
    assert not client.connected
    calls = plane.http_calls
    assert calls[0][0] == "POST" and calls[0][1].endswith("/controller-ticket")
    assert calls[1][0] == "POST" and calls[1][1].endswith("/control-lease")
    assert calls[-1][0] == "DELETE" and calls[-1][1].endswith("/control-lease")


async def test_invalid_session_id_is_reported_as_client_error(plane) -> None:
    with pytest.raises(PortalByteClientError, match="valid UUID"):
        await plane.make_client().connect("not-a-uuid")


async def test_commands_use_increasing_sequences_even_when_concurrent(plane) -> None:
    client = await connected_client(plane)
    try:
        await asyncio.gather(
            client.press("A"), client.advance_frames(3), client.set_paused(True)
        )
        await wait_until(lambda: len(plane.commands) == 3)
        assert sorted(c["sequence"] for c in plane.commands) == [1, 2, 3]
        assert len({c["command_id"] for c in plane.commands}) == 3
        assert all(c["session_id"] == SESSION_ID for c in plane.commands)
    finally:
        await client.close()


async def test_failed_send_does_not_consume_a_sequence_number(plane) -> None:
    client = await connected_client(plane)
    try:
        with pytest.raises(ValueError):
            await client.advance_frames(0)  # Rejected by validation before sending.
        await client.press("A")
        await wait_until(lambda: len(plane.commands) == 1)
        assert plane.commands[0]["sequence"] == 1
    finally:
        await client.close()


async def test_screenshot_with_binary_frame_before_ready_event(plane) -> None:
    plane.on_command = serve_screenshot
    client = await connected_client(plane)
    try:
        assert await client.request_screenshot(timeout=3) == PNG
    finally:
        await client.close()


async def test_stale_binary_frame_is_not_returned_for_a_later_request(plane) -> None:
    stale = b"stale-frame"

    async def respond(plane: FakeControlPlane, envelope: dict) -> None:
        if envelope["command"]["kind"] != "request_screenshot":
            return
        await plane.send_binary(PNG)
        await plane.send_event(
            {
                "kind": "screenshot.ready",
                "request_id": envelope["command_id"],
                "frame_number": 1,
                "content_type": "image/png",
            }
        )

    plane.on_command = respond
    client = await connected_client(plane)
    try:
        await plane.send_binary(stale)  # Arrives while nobody is waiting for it.
        await asyncio.sleep(0.05)
        assert await client.request_screenshot(timeout=3) == PNG
    finally:
        await client.close()


async def test_screenshot_does_not_swallow_unrelated_events(plane) -> None:
    async def respond(plane: FakeControlPlane, envelope: dict) -> None:
        if envelope["command"]["kind"] != "request_screenshot":
            return
        await plane.send_event({"kind": "frames.advanced", "frames": 2, "frame_number": 9})
        await serve_screenshot(plane, envelope)

    plane.on_command = respond
    client = await connected_client(plane)
    try:
        assert await client.request_screenshot(timeout=3) == PNG
        event = await client.next_event(timeout=1)
        assert event["event"]["kind"] == "frames.advanced"
    finally:
        await client.close()


async def test_screenshot_rejection_is_reported(plane) -> None:
    async def reject(plane: FakeControlPlane, envelope: dict) -> None:
        await plane.send_event(
            {
                "kind": "command.rejected",
                "command_id": envelope["command_id"],
                "code": "lease_expired",
                "message": "Lease expired.",
            }
        )

    plane.on_command = reject
    client = await connected_client(plane)
    try:
        with pytest.raises(PortalByteClientError, match="lease_expired"):
            await client.request_screenshot(timeout=3)
    finally:
        await client.close()


async def test_screenshot_times_out_when_runtime_never_answers(plane) -> None:
    client = await connected_client(plane)
    try:
        with pytest.raises(TimeoutError, match="screenshot"):
            await client.request_screenshot(timeout=0.1)
        # A timeout must not wedge the client: later commands still work.
        await client.press("A")
    finally:
        await client.close()


async def test_next_event_times_out_without_events(plane) -> None:
    client = await connected_client(plane)
    try:
        with pytest.raises(TimeoutError):
            await client.next_event(timeout=0.05)
    finally:
        await client.close()


async def test_revocation_stops_control_and_fails_pending_screenshot(plane) -> None:
    client = await connected_client(plane)
    try:
        pending = asyncio.create_task(client.request_screenshot(timeout=3))
        await wait_until(lambda: len(plane.commands) == 1)
        await plane.send_json({"message_type": "control.revoked"})
        with pytest.raises(PortalByteClientError, match="revoked"):
            await pending
        assert not client.connected
        with pytest.raises(PortalByteClientError, match="revoked"):
            await client.press("A")
        assert (await client.next_event(timeout=1))["message_type"] == "control.revoked"
    finally:
        await client.close()


async def test_runtime_disconnect_makes_the_client_unusable(plane) -> None:
    client = await connected_client(plane)
    try:
        await plane.send_json({"message_type": "runtime.disconnected"})
        await wait_until(lambda: not client.connected)
        with pytest.raises(PortalByteClientError, match="runtime disconnected"):
            await client.advance_frames(1)
    finally:
        await client.close()


async def test_server_closing_the_socket_is_detected(plane) -> None:
    client = await connected_client(plane)
    try:
        await plane.close_socket()
        await wait_until(lambda: not client.connected)
        assert (await client.next_event(timeout=1))["message_type"] == "connection.closed"
        with pytest.raises(PortalByteClientError, match="No active"):
            await client.press("A")
    finally:
        await client.close()


async def test_failed_lease_renewal_is_surfaced_and_stops_control(plane) -> None:
    plane.fail_renewal = True
    client = await connected_client(plane, lease_renew_interval=0.01)
    try:
        await wait_until(lambda: not client.connected)
        event = await client.next_event(timeout=1)
        assert event["message_type"] == "control.renewal_failed"
        assert "lease revoked" in event["message"]
    finally:
        await client.close()


async def test_event_queue_is_bounded_and_keeps_the_newest_events(plane) -> None:
    client = await connected_client(plane)
    try:
        for index in range(300):
            client._publish({"message_type": "event", "n": index})
        first = await client.next_event(timeout=1)
        assert first["n"] == 300 - 256
    finally:
        await client.close()
